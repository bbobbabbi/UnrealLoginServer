# 게임 서버 레지스트리 구현 계획

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 언리얼 리슨 서버가 방을 열 때 자기 IP를 웹 서버에 등록하고, 클라이언트는 등록된 방 목록을 받아 검증을 거쳐 접속한다.

**Architecture:** Flask 웹 서버에 `game_servers` 테이블과 엔드포인트 4개를 추가하고 `/login`을 확장한다. 언리얼 쪽은 HTTP 전송 계층(`WebApiClient`)을 떼어낸 뒤 그 위에 인증(`UDataGameInstanceSubsystem`)과 레지스트리(`UServerRegistrySubsystem`)를 나란히 둔다. 웹 서버는 방 목록 관리자일 뿐 게임 트래픽 경유지가 아니다.

**Tech Stack:** Python 3 / Flask / PyMySQL / MySQL, Unreal Engine 5.8 C++ (HTTP, Json, UMG, Sockets 모듈)

**Spec:** `docs/superpowers/specs/2026-08-27-server-registry-design.md`

## Global Constraints

- 웹 서버 프로그래밍은 Python으로만 한다 (`docs/todo.md.txt` 규칙 1).
- 언리얼에서 서버를 호출하는 코드는 C++로만 작성한다. 블루프린트로 로직을 만들지 않는다 (규칙 6).
- 언리얼과 서버는 HTTP + JSON으로 통신한다 (규칙 4).
- 응답 규약은 기존 그대로 유지한다. 성공은 `{"result": "ok", ...}`, 실패는 `{"result": "fail", "reason": "..."}`.
- `SERVER_TTL_SECONDS = 30`, 하트비트 주기 `10초`, `DEFAULT_GAME_PORT = 7777`.
- 커밋 메시지는 기존 형식을 따른다: `feat: 한국어 설명`, `fix: …`, `refactor: …`, `docs: …`.
- 주석과 사용자 대면 문구는 한국어로 쓴다.
- 기존 코드 스타일을 그대로 따른다. 요청 범위 밖의 코드는 손대지 않는다.

## 사전 준비

각 Python 태스크는 웹 서버가 떠 있어야 검증할 수 있다. 별도 터미널에서 다음을 실행해두고, `app.py`를 고칠 때마다 재시작한다.

```bash
python Server/app.py
```

MySQL이 켜져 있고 `logindata` 데이터베이스가 있어야 한다.

## File Structure

| 파일 | 상태 | 책임 |
|---|---|---|
| `Server/schema.sql` | 수정 | `game_servers` 테이블 정의 |
| `Server/app.py` | 수정 | 엔드포인트 4개 추가, `/login` 확장, 공용 헬퍼 |
| `Server/test_api.py` | 수정 | 케이스 5–15 추가 |
| `Source/L20260713_Day03/WebApiClient.h/.cpp` | 신규 | HTTP + JSON 전송만. UObject 아님 |
| `Source/L20260713_Day03/ServerRegistrySubsystem.h/.cpp` | 신규 | 등록 · 하트비트 · 해제 · 목록 |
| `Source/L20260713_Day03/ServerListWidget.h/.cpp` | 신규 | 방 목록 화면과 목록 한 줄 위젯 |
| `Source/L20260713_Day03/DataGameInstanceSubsystem.h/.cpp` | 수정 | 인증. config화, 로그인 확장 |
| `Source/L20260713_Day03/Title/TitleWidgetBase.h/.cpp` | 수정 | 방 열기 흐름, 목록 버튼, 접속 실패 처리 |
| `Source/L20260713_Day03/Title/TitlePC.h/.cpp` | 수정 | 목록 위젯 열고 닫기 |
| `Source/L20260713_Day03/L20260713_Day03.Build.cs` | 수정 | `"Sockets"` 모듈 |
| `Config/DefaultGame.ini` | 수정 | `WebServerURL` 기본값 |
| `README.md` | 신규 | 실행 · 설정 · 문제 해결 |

## 언리얼 태스크의 검증 방법

프로젝트에 언리얼 자동화 테스트가 없다. C++ 태스크의 검증은 **컴파일 통과**와 **에디터에서의 수동 확인**이다. 이 사실을 숨기지 않는다 — 테스트가 없는 코드라는 뜻이다.

컴파일 명령 (PowerShell, 프로젝트 루트에서):

```powershell
& "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" L20260713_Day03Editor Win64 Development -Project="C:\Work\Day06\L20260713_Day03\L20260713_Day03.uproject" -WaitMutex
```

기대: 마지막 줄에 오류 없이 종료. 에디터가 열려 있으면 파일 잠금으로 실패하므로 닫고 실행한다.

---

## Task 1: `game_servers` 테이블과 `/server/register`

**Files:**
- Modify: `Server/schema.sql`
- Modify: `Server/app.py`
- Test: `Server/test_api.py`

**Interfaces:**
- Consumes: 없음 (첫 태스크)
- Produces:
  - `POST /server/register` — 요청 `{user_id, passwd, ip, port}` → 성공 `{"result":"ok","server_key":"<32자 hex>"}`, 실패 `invalid_login`(401) / `bad_request`(400)
  - `hash_password(raw) -> str` (기존)
  - `find_user(cur, user_id, passwd) -> dict | None` — `nickname`, `level` 컬럼을 담은 행 또는 `None`
  - `delete_stale_servers(cur) -> None`
  - `SERVER_TTL_SECONDS = 30`, `DEFAULT_GAME_PORT = 7777`

- [ ] **Step 1: 테이블 정의를 추가한다**

`Server/schema.sql` 맨 끝에 붙인다. 기존 `users` 정의는 건드리지 않는다.

```sql

CREATE TABLE IF NOT EXISTS game_servers (
  idx            INT AUTO_INCREMENT PRIMARY KEY,
  ip             VARCHAR(45) NOT NULL,
  port           INT         NOT NULL,
  host_user_id   VARCHAR(32) NOT NULL,
  server_key     CHAR(32)    NOT NULL,
  last_heartbeat DATETIME    NOT NULL,
  UNIQUE KEY uk_addr (ip, port),
  CONSTRAINT fk_host FOREIGN KEY (host_user_id) REFERENCES users(user_id)
);
```

- [ ] **Step 2: 테이블을 실제 DB에 만든다**

```bash
mysql -u root -p1234567890 logindata < Server/schema.sql
```

확인:

```bash
mysql -u root -p1234567890 -e "USE logindata; DESCRIBE game_servers;"
```

기대: 컬럼 6개(`idx`, `ip`, `port`, `host_user_id`, `server_key`, `last_heartbeat`)가 출력된다.

- [ ] **Step 3: 실패하는 테스트를 쓴다**

`Server/test_api.py`의 `NICKNAME = "테스트닉"` 아래에 상수를 추가한다.

```python
# RFC 5737 문서화 예약 대역. 실제 장비 주소와 겹치지 않는다.
SERVER_IP = "203.0.113.10"
SERVER_IP2 = "203.0.113.11"
UNKNOWN_IP = "203.0.113.99"
SERVER_PORT = 7777

server_key = None
```

`post()` 아래에 헬퍼를 추가한다.

```python
def get(path):
    return requests.get(BASE + path, timeout=10)


def find_server(servers, ip, port):
    for entry in servers:
        if entry.get("ip") == ip and entry.get("port") == port:
            return entry
    return None
```

`case4_login_wrong_password()` 아래에 케이스 두 개를 추가한다.

```python
def case5_register_server():
    global server_key
    r = post("/server/register",
             {"user_id": USER_ID, "passwd": PASSWD, "ip": SERVER_IP, "port": SERVER_PORT})
    body = r.json() if r.status_code == 200 else {}
    key = body.get("server_key") or ""
    ok = r.status_code == 200 and body.get("result") == "ok" and len(key) == 32
    if ok:
        server_key = key
    return check("5. 서버 등록", ok,
                 "status=%d body=%s" % (r.status_code, r.text))


def case6_register_wrong_password():
    r = post("/server/register",
             {"user_id": USER_ID, "passwd": WRONG_PASSWD, "ip": SERVER_IP2, "port": SERVER_PORT})
    ok = r.status_code == 401 and r.json().get("reason") == "invalid_login"
    check("6. 틀린 비밀번호로 서버 등록 거부", ok,
          "status=%d body=%s" % (r.status_code, r.text))
```

`main()`의 `case4_login_wrong_password()` 다음 줄에 추가한다.

```python
    if not case5_register_server():
        print("-" * 48)
        print("5번이 실패해 서버 관련 케이스를 건너뛴다.")
        sys.exit(1)

    case6_register_wrong_password()
```

- [ ] **Step 4: 테스트가 실패하는 것을 확인한다**

Run: `python Server/test_api.py`
Expected: 1–4는 PASS, `5. 서버 등록`이 FAIL (`status=404`, Flask가 라우트를 모른다). 5번 실패로 종료.

- [ ] **Step 5: 공용 헬퍼를 추가한다**

`Server/app.py` 상단의 `import hashlib` 아래에 추가한다.

```python
import secrets
```

`DB_CHARSET` 아래에 상수를 추가한다.

```python
SERVER_TTL_SECONDS = 30
DEFAULT_GAME_PORT = 7777
```

`fail()` 아래에 헬퍼 두 개를 추가한다.

```python
def find_user(cur, user_id, passwd):
    """계정이 맞으면 nickname·level 행을, 아니면 None을 돌려준다."""
    cur.execute(
        "SELECT nickname, level FROM users"
        " WHERE user_id = %s AND passwd = %s",
        (user_id, hash_password(passwd)),
    )
    return cur.fetchone()


def delete_stale_servers(cur):
    """하트비트가 끊긴 방을 지운다. 별도 배치 없이 요청 처리 중에 정리한다."""
    cur.execute(
        "DELETE FROM game_servers"
        " WHERE last_heartbeat < NOW() - INTERVAL %s SECOND",
        (SERVER_TTL_SECONDS,),
    )
```

- [ ] **Step 6: `/login`이 새 헬퍼를 쓰도록 바꾼다**

`login()` 안의 조회 부분만 교체한다. 다른 줄은 그대로 둔다.

```python
            with conn.cursor() as cur:
                row = find_user(cur, user_id, passwd)
```

(기존의 `cur.execute("SELECT nickname, level FROM users ...")`와 `row = cur.fetchone()` 두 문장을 위 한 줄로 대체한다.)

- [ ] **Step 7: `/server/register`를 구현한다**

`login()` 함수 아래, `if __name__ == "__main__":` 위에 추가한다.

```python
@app.post("/server/register")
def register_server():
    try:
        body = request.get_json(silent=True) or {}
        user_id = (body.get("user_id") or "").strip()
        passwd = body.get("passwd") or ""
        ip = (body.get("ip") or "").strip()

        try:
            port = int(body.get("port") or 0)
        except (TypeError, ValueError):
            return fail("bad_request", 400)

        if not user_id or not passwd or not ip or port <= 0:
            return fail("bad_request", 400)

        server_key = secrets.token_hex(16)

        conn = get_connection()
        try:
            with conn.cursor() as cur:
                if find_user(cur, user_id, passwd) is None:
                    return fail("invalid_login", 401)

                delete_stale_servers(cur)

                # 같은 주소로 다시 열면 행을 늘리지 않고 덮어쓴다.
                cur.execute(
                    "INSERT INTO game_servers"
                    " (ip, port, host_user_id, server_key, last_heartbeat)"
                    " VALUES (%s, %s, %s, %s, NOW())"
                    " ON DUPLICATE KEY UPDATE"
                    "   host_user_id = %s, server_key = %s, last_heartbeat = NOW()",
                    (ip, port, user_id, server_key, user_id, server_key),
                )
            conn.commit()
        finally:
            conn.close()

        return jsonify({"result": "ok", "server_key": server_key})
    except Exception:
        app.logger.exception("register_server failed")
        return fail("server_error", 500)
```

- [ ] **Step 8: 서버를 재시작하고 테스트가 통과하는지 확인한다**

웹 서버 터미널에서 `Ctrl+C` 후 `python Server/app.py`로 재시작한다.

Run: `python Server/test_api.py`
Expected: 1–6 전부 PASS, 마지막 줄 `전체 통과`

- [ ] **Step 9: 커밋한다**

```bash
git add Server/schema.sql Server/app.py Server/test_api.py
git commit -m "feat: 게임 서버 등록 엔드포인트와 game_servers 테이블 추가"
```

---

## Task 2: `GET /servers`

**Files:**
- Modify: `Server/app.py`
- Test: `Server/test_api.py`

**Interfaces:**
- Consumes: Task 1의 `delete_stale_servers(cur)`, `game_servers` 테이블
- Produces: `GET /servers` → `{"result":"ok","servers":[{"ip":"...","port":7777,"nickname":"..."}]}`

- [ ] **Step 1: 실패하는 테스트를 쓴다**

`case6_register_wrong_password()` 아래에 추가한다.

```python
def case7_list_contains_server():
    r = get("/servers")
    body = r.json() if r.status_code == 200 else {}
    entry = find_server(body.get("servers") or [], SERVER_IP, SERVER_PORT)
    ok = (
        r.status_code == 200
        and body.get("result") == "ok"
        and entry is not None
        and entry.get("nickname") == NICKNAME
    )
    check("7. 목록에 등록한 방이 닉네임과 함께 보임", ok,
          "status=%d body=%s" % (r.status_code, r.text))
```

`main()`의 `case6_register_wrong_password()` 다음 줄에 추가한다.

```python
    case7_list_contains_server()
```

- [ ] **Step 2: 테스트가 실패하는 것을 확인한다**

Run: `python Server/test_api.py`
Expected: `7. 목록에 등록한 방이 닉네임과 함께 보임`이 FAIL (`status=404`)

- [ ] **Step 3: `GET /servers`를 구현한다**

`register_server()` 아래에 추가한다.

```python
@app.get("/servers")
def list_servers():
    try:
        conn = get_connection()
        try:
            with conn.cursor() as cur:
                delete_stale_servers(cur)

                # 닉네임은 복사해두지 않고 조회 시점에 붙인다.
                cur.execute(
                    "SELECT s.ip, s.port, u.nickname"
                    "  FROM game_servers s"
                    "  JOIN users u ON u.user_id = s.host_user_id"
                    " ORDER BY s.idx"
                )
                rows = cur.fetchall()
            conn.commit()
        finally:
            conn.close()

        return jsonify({"result": "ok", "servers": rows})
    except Exception:
        app.logger.exception("list_servers failed")
        return fail("server_error", 500)
```

- [ ] **Step 4: 서버를 재시작하고 테스트가 통과하는지 확인한다**

Run: `python Server/test_api.py`
Expected: 1–7 전부 PASS

- [ ] **Step 5: 커밋한다**

```bash
git add Server/app.py Server/test_api.py
git commit -m "feat: 열려 있는 게임 서버 목록 조회 엔드포인트 추가"
```

---

## Task 3: `/login`에 서버 주소 검증 추가

**Files:**
- Modify: `Server/app.py`
- Test: `Server/test_api.py`

**Interfaces:**
- Consumes: Task 1의 `find_user`, `delete_stale_servers`, `DEFAULT_GAME_PORT`
- Produces: `POST /login`이 선택 항목 `server_ip`, `server_port`를 받는다. 등록되지 않은 주소면 `server_not_found`(404)

- [ ] **Step 1: 실패하는 테스트를 쓴다**

`case7_list_contains_server()` 아래에 추가한다.

```python
def case8_login_with_registered_server():
    r = post("/login", {"user_id": USER_ID, "passwd": PASSWD,
                        "server_ip": SERVER_IP, "server_port": SERVER_PORT})
    ok = r.status_code == 200 and r.json().get("result") == "ok"
    check("8. 등록된 주소로 로그인", ok,
          "status=%d body=%s" % (r.status_code, r.text))


def case9_login_with_unknown_server():
    r = post("/login", {"user_id": USER_ID, "passwd": PASSWD,
                        "server_ip": UNKNOWN_IP, "server_port": SERVER_PORT})
    ok = r.status_code == 404 and r.json().get("reason") == "server_not_found"
    check("9. 미등록 주소로 로그인 거부", ok,
          "status=%d body=%s" % (r.status_code, r.text))
```

`main()`의 `case7_list_contains_server()` 다음 줄에 추가한다.

```python
    case8_login_with_registered_server()
    case9_login_with_unknown_server()
```

- [ ] **Step 2: 테스트가 실패하는 것을 확인한다**

Run: `python Server/test_api.py`
Expected: 8은 PASS (검증이 없으니 그냥 로그인 성공), **9가 FAIL** — `status=200`이 나온다. 미등록 주소를 걸러내지 못하고 있다는 뜻이다.

- [ ] **Step 3: `/login`에 검증을 넣는다**

`login()`의 `with conn.cursor() as cur:` 블록을 아래로 교체한다. `server_ip`는 함수 앞부분에서 `body`에서 꺼낸다.

`user_id`, `passwd`를 꺼내는 줄 아래에 추가:

```python
        server_ip = (body.get("server_ip") or "").strip()
```

조회 블록 교체:

```python
        conn = get_connection()
        try:
            with conn.cursor() as cur:
                row = find_user(cur, user_id, passwd)
                if row is None:
                    return fail("invalid_login", 401)

                # 계정 확인이 먼저다. 비밀번호가 틀렸는데 server_not_found가
                # 돌아오면 사용자가 원인을 잘못 짚는다.
                if server_ip:
                    try:
                        server_port = int(body.get("server_port") or DEFAULT_GAME_PORT)
                    except (TypeError, ValueError):
                        return fail("bad_request", 400)

                    delete_stale_servers(cur)
                    cur.execute(
                        "SELECT idx FROM game_servers WHERE ip = %s AND port = %s",
                        (server_ip, server_port),
                    )
                    if cur.fetchone() is None:
                        return fail("server_not_found", 404)
            conn.commit()
        finally:
            conn.close()

        return jsonify({
            "result": "ok",
            "nickname": row["nickname"],
            "level": row["level"],
        })
```

기존의 `if row is None: return fail("invalid_login", 401)`이 `finally` 바깥에 남아 있으면 지운다. 위 블록 안으로 옮겼다.

`delete_stale_servers`가 행을 지우므로 `conn.commit()`이 필요하다. 기존 `/login`에는 없던 호출이다.

- [ ] **Step 4: 테스트가 통과하는지 확인한다**

Run: `python Server/test_api.py`
Expected: 1–9 전부 PASS. 3번(`server_ip` 없는 로그인)도 계속 PASS여야 한다 — 선택 항목이라는 뜻이다.

- [ ] **Step 5: 커밋한다**

```bash
git add Server/app.py Server/test_api.py
git commit -m "feat: 로그인 시 접속 대상 서버가 등록됐는지 검증"
```

---

## Task 4: 하트비트와 등록 해제

**Files:**
- Modify: `Server/app.py`
- Test: `Server/test_api.py`

**Interfaces:**
- Consumes: Task 1의 `game_servers` 테이블, Task 2의 `GET /servers`
- Produces:
  - `POST /server/heartbeat` — `{server_key}` → `{"result":"ok"}` 또는 `invalid_server_key`(404)
  - `POST /server/unregister` — `{server_key}` → `{"result":"ok"}` 또는 `invalid_server_key`(404)

- [ ] **Step 1: 실패하는 테스트를 쓴다**

`case9_login_with_unknown_server()` 아래에 추가한다.

```python
def case10_heartbeat():
    # 같은 초 안에 두 번 보낸다. rowcount로 존재 여부를 판단하면
    # 두 번째가 "변경된 행 0"이 되어 살아 있는 방을 거절한다.
    r1 = post("/server/heartbeat", {"server_key": server_key})
    r2 = post("/server/heartbeat", {"server_key": server_key})
    ok = (
        r1.status_code == 200 and r1.json().get("result") == "ok"
        and r2.status_code == 200 and r2.json().get("result") == "ok"
    )
    check("10. 하트비트 연속 두 번", ok,
          "1차 status=%d body=%s / 2차 status=%d body=%s"
          % (r1.status_code, r1.text, r2.status_code, r2.text))


def case11_heartbeat_bad_key():
    r = post("/server/heartbeat", {"server_key": "0" * 32})
    ok = r.status_code == 404 and r.json().get("reason") == "invalid_server_key"
    check("11. 잘못된 key로 하트비트 거부", ok,
          "status=%d body=%s" % (r.status_code, r.text))


def count_our_rooms():
    servers = (get("/servers").json() or {}).get("servers") or []
    return len([s for s in servers
                if s.get("ip") == SERVER_IP and s.get("port") == SERVER_PORT])


def case12_reregister_same_address():
    global server_key
    old_key = server_key
    r = post("/server/register",
             {"user_id": USER_ID, "passwd": PASSWD, "ip": SERVER_IP, "port": SERVER_PORT})
    body = r.json() if r.status_code == 200 else {}
    new_key = body.get("server_key") or ""
    ok = (
        r.status_code == 200
        and len(new_key) == 32
        and new_key != old_key
        and count_our_rooms() == 1
    )
    if new_key:
        server_key = new_key
    check("12. 같은 주소 재등록 시 중복되지 않고 새 key 발급", ok,
          "status=%d body=%s rooms=%d" % (r.status_code, r.text, count_our_rooms()))


def case13_unregister():
    r = post("/server/unregister", {"server_key": server_key})
    ok = (
        r.status_code == 200
        and r.json().get("result") == "ok"
        and count_our_rooms() == 0
    )
    check("13. 등록 해제 후 목록에서 사라짐", ok,
          "status=%d body=%s" % (r.status_code, r.text))


def case14_login_after_unregister():
    r = post("/login", {"user_id": USER_ID, "passwd": PASSWD,
                        "server_ip": SERVER_IP, "server_port": SERVER_PORT})
    ok = r.status_code == 404 and r.json().get("reason") == "server_not_found"
    check("14. 해제된 주소로 로그인 거부", ok,
          "status=%d body=%s" % (r.status_code, r.text))
```

`main()`의 `case9_login_with_unknown_server()` 다음 줄에 추가한다.

```python
    case10_heartbeat()
    case11_heartbeat_bad_key()
    case12_reregister_same_address()
    case13_unregister()
    case14_login_after_unregister()
```

- [ ] **Step 2: 테스트가 실패하는 것을 확인한다**

Run: `python Server/test_api.py`
Expected: 10, 11, 13, 14가 FAIL (`status=404`, 라우트 없음). 12는 PASS.

- [ ] **Step 3: `/server/heartbeat`를 구현한다**

`list_servers()` 아래에 추가한다.

```python
@app.post("/server/heartbeat")
def heartbeat_server():
    try:
        body = request.get_json(silent=True) or {}
        server_key = (body.get("server_key") or "").strip()

        if not server_key:
            return fail("bad_request", 400)

        conn = get_connection()
        try:
            with conn.cursor() as cur:
                # 조회와 갱신을 나눈다. UPDATE의 rowcount는 "변경된 행 수"라서
                # 같은 초에 두 번 오면 0이 되고, 살아 있는 방을 잘못 거절한다.
                cur.execute(
                    "SELECT idx FROM game_servers WHERE server_key = %s",
                    (server_key,),
                )
                if cur.fetchone() is None:
                    return fail("invalid_server_key", 404)

                cur.execute(
                    "UPDATE game_servers SET last_heartbeat = NOW()"
                    " WHERE server_key = %s",
                    (server_key,),
                )
            conn.commit()
        finally:
            conn.close()

        return jsonify({"result": "ok"})
    except Exception:
        app.logger.exception("heartbeat_server failed")
        return fail("server_error", 500)
```

- [ ] **Step 4: `/server/unregister`를 구현한다**

`heartbeat_server()` 아래에 추가한다.

```python
@app.post("/server/unregister")
def unregister_server():
    try:
        body = request.get_json(silent=True) or {}
        server_key = (body.get("server_key") or "").strip()

        if not server_key:
            return fail("bad_request", 400)

        conn = get_connection()
        try:
            with conn.cursor() as cur:
                # DELETE의 rowcount는 실제 삭제된 행 수라 그대로 써도 된다.
                cur.execute(
                    "DELETE FROM game_servers WHERE server_key = %s",
                    (server_key,),
                )
                deleted = cur.rowcount
            conn.commit()
        finally:
            conn.close()

        if deleted == 0:
            return fail("invalid_server_key", 404)

        return jsonify({"result": "ok"})
    except Exception:
        app.logger.exception("unregister_server failed")
        return fail("server_error", 500)
```

- [ ] **Step 5: 테스트가 통과하는지 확인한다**

Run: `python Server/test_api.py`
Expected: 1–14 전부 PASS

- [ ] **Step 6: 커밋한다**

```bash
git add Server/app.py Server/test_api.py
git commit -m "feat: 게임 서버 하트비트와 등록 해제 엔드포인트 추가"
```

---

## Task 5: TTL 만료 테스트

**Files:**
- Test: `Server/test_api.py`

**Interfaces:**
- Consumes: Task 1–4의 모든 엔드포인트
- Produces: 없음 (검증만)

TTL 정리는 Task 1에서 이미 구현했다. 이 태스크는 그것이 실제로 동작하는지 확인한다. **35초를 기다린다.**

- [ ] **Step 1: 테스트를 쓴다**

`case14_login_after_unregister()` 아래에 추가한다.

```python
def case15_ttl_expiry():
    r = post("/server/register",
             {"user_id": USER_ID, "passwd": PASSWD, "ip": SERVER_IP, "port": SERVER_PORT})
    if r.status_code != 200:
        check("15. TTL 만료로 방 제거", False,
              "재등록 실패 status=%d body=%s" % (r.status_code, r.text))
        return

    print("      TTL(30초) 만료를 확인하려고 35초 기다린다...")
    time.sleep(35)

    ok = count_our_rooms() == 0
    check("15. TTL 만료로 방 제거", ok, "35초 뒤에도 목록에 남아 있다")
```

`main()`의 `case14_login_after_unregister()` 다음 줄에 추가한다.

```python
    case15_ttl_expiry()
```

- [ ] **Step 2: 테스트를 돌려 통과하는지 확인한다**

Run: `python Server/test_api.py`
Expected: 1–15 전부 PASS. 15번에서 35초 멈춘 뒤 `전체 통과`가 나온다. 전체 실행에 40초쯤 걸린다.

- [ ] **Step 3: 커밋한다**

```bash
git add Server/test_api.py
git commit -m "test: 하트비트가 끊긴 방이 TTL로 제거되는지 검증"
```

---

## Task 6: HTTP 전송 계층 분리

**Files:**
- Create: `Source/L20260713_Day03/WebApiClient.h`
- Create: `Source/L20260713_Day03/WebApiClient.cpp`
- Modify: `Source/L20260713_Day03/DataGameInstanceSubsystem.h`
- Modify: `Source/L20260713_Day03/DataGameInstanceSubsystem.cpp`
- Modify: `Source/L20260713_Day03/L20260713_Day03.Build.cs`

**Interfaces:**
- Consumes: 없음
- Produces:
  - `WebApi::FOnJsonResponse = TFunction<void(bool bOk, const TSharedPtr<FJsonObject>& Json, const FString& FailReason)>`
  - `void WebApi::PostJson(const FString& BaseUrl, const FString& Endpoint, const TSharedRef<FJsonObject>& Body, FOnJsonResponse OnComplete)`
  - `void WebApi::Get(const FString& BaseUrl, const FString& Endpoint, FOnJsonResponse OnComplete)`
  - `static FString UDataGameInstanceSubsystem::ReasonToMessage(const FString& Reason)` — **private에서 public으로 올린다.** Task 8의 레지스트리가 같은 문구 표를 쓴다.

동작은 바뀌지 않는다. 순수 리팩터링이라 로그인·회원가입이 전과 똑같이 동작해야 한다.

- [ ] **Step 1: `Sockets` 모듈을 추가한다**

`Source/L20260713_Day03/L20260713_Day03.Build.cs`의 `PublicDependencyModuleNames` 배열에서 `"Json"` 뒤에 추가한다.

```csharp
			"UMG",
			"HTTP",
			"Json",
			"Sockets"
```

Task 8의 IP 조회에 필요하다. 여기서 함께 넣어 빌드 설정 변경을 한 번으로 끝낸다.

- [ ] **Step 2: `WebApiClient.h`를 만든다**

```cpp
// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"

class FJsonObject;

/** 웹 서버와의 HTTP + JSON 통신. 상태를 갖지 않는다. */
namespace WebApi
{
	/** bOk는 연결 성공과 result=="ok"를 모두 만족할 때만 true. */
	using FOnJsonResponse = TFunction<void(bool bOk, const TSharedPtr<FJsonObject>& Json, const FString& FailReason)>;

	void PostJson(
		const FString& BaseUrl,
		const FString& Endpoint,
		const TSharedRef<FJsonObject>& Body,
		FOnJsonResponse OnComplete);

	void Get(
		const FString& BaseUrl,
		const FString& Endpoint,
		FOnJsonResponse OnComplete);
}
```

- [ ] **Step 3: `WebApiClient.cpp`를 만든다**

기존 `UDataGameInstanceSubsystem::SendJsonRequest`의 본문을 그대로 옮기고, 응답 처리를 두 메서드가 함께 쓰도록 뺀다.

```cpp
// Fill out your copyright notice in the Description page of Project Settings.


#include "WebApiClient.h"

#include "HttpModule.h"
#include "Dom/JsonObject.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	FHttpRequestRef MakeRequest(const FString& Url, const FString& Verb)
	{
		const FHttpRequestRef Request = FHttpModule::Get().CreateRequest();
		Request->SetURL(Url);
		Request->SetVerb(Verb);
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json; charset=utf-8"));
		Request->SetTimeout(10.f);
		return Request;
	}

	void HandleResponse(
		FHttpResponsePtr Response,
		bool bConnectedSuccessfully,
		const WebApi::FOnJsonResponse& OnComplete)
	{
		if (!bConnectedSuccessfully || !Response.IsValid())
		{
			UE_LOG(LogTemp, Warning, TEXT("[WebApi] 연결 실패"));
			OnComplete(false, nullptr, TEXT("connection_failed"));
			return;
		}

		const FString Content = Response->GetContentAsString();
		UE_LOG(LogTemp, Log, TEXT("[WebApi] %d %s"), Response->GetResponseCode(), *Content);

		TSharedPtr<FJsonObject> Json;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Content);
		if (!FJsonSerializer::Deserialize(Reader, Json) || !Json.IsValid())
		{
			OnComplete(false, nullptr, TEXT("server_error"));
			return;
		}

		FString Result;
		Json->TryGetStringField(TEXT("result"), Result);
		if (Result == TEXT("ok"))
		{
			OnComplete(true, Json, FString());
			return;
		}

		FString Reason;
		Json->TryGetStringField(TEXT("reason"), Reason);
		OnComplete(false, Json, Reason.IsEmpty() ? TEXT("server_error") : Reason);
	}
}

void WebApi::PostJson(
	const FString& BaseUrl,
	const FString& Endpoint,
	const TSharedRef<FJsonObject>& Body,
	FOnJsonResponse OnComplete)
{
	FString Payload;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Payload);
	FJsonSerializer::Serialize(Body, Writer);

	const FString Url = BaseUrl + Endpoint;
	UE_LOG(LogTemp, Log, TEXT("[WebApi] POST %s"), *Url);

	const FHttpRequestRef Request = MakeRequest(Url, TEXT("POST"));
	Request->SetContentAsString(Payload);

	Request->OnProcessRequestComplete().BindLambda(
		[OnComplete](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnectedSuccessfully)
		{
			HandleResponse(Response, bConnectedSuccessfully, OnComplete);
		});

	Request->ProcessRequest();
}

void WebApi::Get(
	const FString& BaseUrl,
	const FString& Endpoint,
	FOnJsonResponse OnComplete)
{
	const FString Url = BaseUrl + Endpoint;
	UE_LOG(LogTemp, Log, TEXT("[WebApi] GET %s"), *Url);

	const FHttpRequestRef Request = MakeRequest(Url, TEXT("GET"));

	Request->OnProcessRequestComplete().BindLambda(
		[OnComplete](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnectedSuccessfully)
		{
			HandleResponse(Response, bConnectedSuccessfully, OnComplete);
		});

	Request->ProcessRequest();
}
```

- [ ] **Step 4: 헤더에서 `SendJsonRequest`를 지우고 `ReasonToMessage`를 public으로 올린다**

`DataGameInstanceSubsystem.h`의 `private:` 블록을 아래로 바꾼다.

```cpp
	/** 실패 사유를 화면에 띄울 한국어 문구로 바꾼다. 레지스트리도 같은 표를 쓴다. */
	static FString ReasonToMessage(const FString& Reason);

private:
	/** 요청 하나가 끝나기 전에 다음 요청이 나가는 것을 막는다. */
	bool bRequestInFlight = false;
};
```

`SendJsonRequest` 선언과 기존 `static FString ReasonToMessage(...)` 선언을 지운다. `ReasonToMessage`는 위처럼 `public:` 영역 끝(마지막 `UFUNCTION` 아래)에 둔다.

- [ ] **Step 5: `.cpp`에서 `SendJsonRequest`를 지우고 호출부를 바꾼다**

`DataGameInstanceSubsystem.cpp`에서:

1. `#include` 목록을 정리한다. HTTP·Json 관련 include는 전송 계층으로 옮겼으므로 아래만 남긴다.

```cpp
#include "DataGameInstanceSubsystem.h"

#include "Dom/JsonObject.h"

#include "WebApiClient.h"
```

2. `UDataGameInstanceSubsystem::SendJsonRequest(...)` 함수 정의 전체를 삭제한다.

3. `RequestLogin`과 `RequestSignup` 안의 `SendJsonRequest(TEXT("/login"), Body, ...)` 호출을 아래 형태로 바꾼다. 람다 본문은 그대로 둔다.

```cpp
	WebApi::PostJson(WebServerURL, TEXT("/login"), Body,
```

```cpp
	WebApi::PostJson(WebServerURL, TEXT("/signup"), Body,
```

- [ ] **Step 6: 컴파일한다**

에디터를 닫고 실행한다.

```powershell
& "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" L20260713_Day03Editor Win64 Development -Project="C:\Work\Day06\L20260713_Day03\L20260713_Day03.uproject" -WaitMutex
```

Expected: 오류 없이 종료

- [ ] **Step 7: 동작이 그대로인지 확인한다**

웹 서버를 켠 상태로 에디터를 열고 Title 맵에서 PIE 실행:
1. 회원가입 버튼 → 새 계정 생성 → "회원가입 완료" 문구
2. Title로 돌아와 그 계정으로 ID/PW 입력 + ServerIP에 아무 값 → Connect → "로그인 중..." 후 로그인 성공 로그

Expected: 리팩터링 전과 동일. 출력 로그 태그만 `[Auth]`에서 `[WebApi]`로 바뀐다.

- [ ] **Step 8: 커밋한다**

```bash
git add Source/L20260713_Day03/WebApiClient.h Source/L20260713_Day03/WebApiClient.cpp Source/L20260713_Day03/DataGameInstanceSubsystem.h Source/L20260713_Day03/DataGameInstanceSubsystem.cpp Source/L20260713_Day03/L20260713_Day03.Build.cs
git commit -m "refactor: HTTP 전송 계층을 WebApiClient로 분리"
```

---

## Task 7: 웹 서버 주소 설정화와 로그인 확장

**Files:**
- Modify: `Source/L20260713_Day03/DataGameInstanceSubsystem.h`
- Modify: `Source/L20260713_Day03/DataGameInstanceSubsystem.cpp`
- Modify: `Config/DefaultGame.ini`

**Interfaces:**
- Consumes: Task 6의 `WebApi::PostJson`, Task 3의 `/login` 확장
- Produces:
  - `UCLASS(Config = Game)` + `UPROPERTY(Config) FString WebServerURL`
  - `void UDataGameInstanceSubsystem::RequestLogin(const FString& InID, const FString& InPW)`
  - `void UDataGameInstanceSubsystem::RequestLoginForServer(const FString& InID, const FString& InPW, const FString& InServerIP, int32 InServerPort)`

**UFUNCTION 기본 인자를 쓰지 않는 이유**: UHT가 `= TEXT("")` 형태의 기본값을 안정적으로 파싱하지 못한다. 진입점을 두 개로 나눠 호출부에서 의도가 드러나게 한다.

- [ ] **Step 1: 헤더를 고친다**

`UCLASS()`를 바꾼다.

```cpp
UCLASS(Config = Game)
```

`WebServerURL` 선언에 `Config`를 넣는다.

```cpp
	/** 로그인 웹 서버 주소. 게임 서버(ServerIP)와는 다른 것이다. Config/DefaultGame.ini에서 바꾼다. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category = "Auth")
	FString WebServerURL = TEXT("http://127.0.0.1:5000");
```

`RequestLogin` 선언 아래에 두 번째 진입점을 추가한다.

```cpp
	UFUNCTION(BlueprintCallable, Category = "Auth")
	void RequestLogin(const FString& InID, const FString& InPW);

	/** 접속 대상 서버가 등록돼 있는지도 함께 확인한다. */
	UFUNCTION(BlueprintCallable, Category = "Auth")
	void RequestLoginForServer(const FString& InID, const FString& InPW,
		const FString& InServerIP, int32 InServerPort);
```

`private:` 블록에 공용 구현을 선언한다.

```cpp
	void SendLoginRequest(const FString& InID, const FString& InPW,
		const FString& InServerIP, int32 InServerPort);
```

- [ ] **Step 2: `.cpp`에서 로그인을 두 진입점 + 공용 구현으로 바꾼다**

기존 `void UDataGameInstanceSubsystem::RequestLogin(const FString& InID, const FString& InPW)` 정의를 아래로 통째 교체한다.

```cpp
void UDataGameInstanceSubsystem::RequestLogin(const FString& InID, const FString& InPW)
{
	SendLoginRequest(InID, InPW, FString(), 0);
}

void UDataGameInstanceSubsystem::RequestLoginForServer(
	const FString& InID, const FString& InPW,
	const FString& InServerIP, int32 InServerPort)
{
	SendLoginRequest(InID, InPW, InServerIP, InServerPort);
}

void UDataGameInstanceSubsystem::SendLoginRequest(
	const FString& InID, const FString& InPW,
	const FString& InServerIP, int32 InServerPort)
{
	if (bRequestInFlight)
	{
		return;
	}
	bRequestInFlight = true;

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("user_id"), InID);
	Body->SetStringField(TEXT("passwd"), InPW);

	// 주소가 비어 있으면 아예 넣지 않는다. 서버 쪽에서 선택 항목으로 다룬다.
	if (!InServerIP.IsEmpty())
	{
		Body->SetStringField(TEXT("server_ip"), InServerIP);
		Body->SetNumberField(TEXT("server_port"), InServerPort > 0 ? InServerPort : 7777);
	}

	// 응답이 늦는 동안 PIE가 멈추면 서브시스템은 사라지지만 요청은 살아남는다. 약한 참조로 잡는다.
	TWeakObjectPtr<UDataGameInstanceSubsystem> WeakThis(this);

	WebApi::PostJson(WebServerURL, TEXT("/login"), Body,
		[WeakThis, InID](bool bOk, const TSharedPtr<FJsonObject>& Json, const FString& FailReason)
		{
			UDataGameInstanceSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			Self->bRequestInFlight = false;

			if (!bOk)
			{
				Self->OnLoginResult.Broadcast(false, ReasonToMessage(FailReason));
				return;
			}

			// 브로드캐스트 전에 상태를 먼저 채운다. 구독자가 갱신된 값을 봐야 한다.
			Self->UserID = InID;
			Json->TryGetStringField(TEXT("nickname"), Self->Nickname);
			Json->TryGetNumberField(TEXT("level"), Self->Level);
			Self->bIsLoggedIn = true;

			UE_LOG(LogTemp, Log, TEXT("[Auth] 로그인 성공 %s Lv.%d"), *Self->Nickname, Self->Level);
			Self->OnLoginResult.Broadcast(true, FString::Printf(TEXT("%s님 환영합니다."), *Self->Nickname));
		});
}
```

- [ ] **Step 3: 새 실패 사유 문구를 추가한다**

`ReasonToMessage`의 `connection_failed` 블록 아래에 추가한다.

```cpp
	if (Reason == TEXT("server_not_found"))
	{
		return TEXT("해당 서버를 찾을 수 없습니다.");
	}
	if (Reason == TEXT("invalid_server_key"))
	{
		return TEXT("서버 등록 정보가 만료되었습니다.");
	}
```

- [ ] **Step 4: `DefaultGame.ini`에 기본값을 넣는다**

`Config/DefaultGame.ini` 맨 끝에 추가한다.

```ini

[/Script/L20260713_Day03.DataGameInstanceSubsystem]
WebServerURL=http://127.0.0.1:5000
```

- [ ] **Step 5: 컴파일한다**

```powershell
& "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" L20260713_Day03Editor Win64 Development -Project="C:\Work\Day06\L20260713_Day03\L20260713_Day03.uproject" -WaitMutex
```

Expected: 오류 없이 종료

- [ ] **Step 6: 설정이 실제로 읽히는지 확인한다**

`Config/DefaultGame.ini`의 값을 일부러 `http://127.0.0.1:5999`(포트 오타)로 바꾸고 PIE에서 Connect를 누른다.

Expected: 로그에 `[WebApi] POST http://127.0.0.1:5999/login`이 찍히고 "서버에 연결할 수 없습니다."가 뜬다. ini가 하드코딩된 기본값을 덮어썼다는 증거다.

확인한 뒤 `5000`으로 되돌린다.

- [ ] **Step 7: 커밋한다**

```bash
git add Source/L20260713_Day03/DataGameInstanceSubsystem.h Source/L20260713_Day03/DataGameInstanceSubsystem.cpp Config/DefaultGame.ini
git commit -m "feat: 웹 서버 주소를 ini 설정으로 빼고 로그인에 서버 주소 검증 추가"
```

---

## Task 8: 서버 레지스트리 서브시스템

**Files:**
- Create: `Source/L20260713_Day03/ServerRegistrySubsystem.h`
- Create: `Source/L20260713_Day03/ServerRegistrySubsystem.cpp`

**Interfaces:**
- Consumes: Task 6의 `WebApi::PostJson`/`WebApi::Get`/`UDataGameInstanceSubsystem::ReasonToMessage`, Task 7의 `WebServerURL`, Task 1·2·4의 엔드포인트
- Produces:
  - `struct FGameServerEntry { FString IP; int32 Port; FString HostNickname; }`
  - `FOnRegisterResult(bool bSuccess, const FString& Message)`
  - `FOnServerListResult(bool bSuccess, const TArray<FGameServerEntry>& Servers)`
  - `void UServerRegistrySubsystem::RegisterServer(const FString& UserID, const FString& Passwd)`
  - `void UServerRegistrySubsystem::UnregisterServer()`
  - `void UServerRegistrySubsystem::RequestServerList()`
  - `bool UServerRegistrySubsystem::IsHosting() const`
  - `FString UServerRegistrySubsystem::GetRegisteredAddress() const` — `"192.168.0.15:7777"` 또는 빈 문자열
  - `static constexpr int32 UServerRegistrySubsystem::DefaultGamePort = 7777`

- [ ] **Step 1: 헤더를 만든다**

```cpp
// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ServerRegistrySubsystem.generated.h"

/** 목록에 실리는 방 하나. */
USTRUCT(BlueprintType)
struct FGameServerEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Server")
	FString IP;

	UPROPERTY(BlueprintReadOnly, Category = "Server")
	int32 Port = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Server")
	FString HostNickname;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRegisterResult, bool, bSuccess, const FString&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnServerListResult, bool, bSuccess, const TArray<FGameServerEntry>&, Servers);

/**
 * 리슨 서버를 웹 서버의 방 목록에 등록하고 살아있음을 알린다.
 * 게임 인스턴스 소유라 레벨이 바뀌어도 하트비트가 이어진다.
 */
UCLASS()
class L20260713_DAY03_API UServerRegistrySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;

	UPROPERTY(BlueprintAssignable, Category = "Server")
	FOnRegisterResult OnRegisterResult;

	UPROPERTY(BlueprintAssignable, Category = "Server")
	FOnServerListResult OnServerListResult;

	/** 이 PC의 주소로 방을 등록한다. 성공하면 하트비트가 시작된다. */
	UFUNCTION(BlueprintCallable, Category = "Server")
	void RegisterServer(const FString& UserID, const FString& Passwd);

	UFUNCTION(BlueprintCallable, Category = "Server")
	void UnregisterServer();

	UFUNCTION(BlueprintCallable, Category = "Server")
	void RequestServerList();

	UFUNCTION(BlueprintPure, Category = "Server")
	bool IsHosting() const { return !ServerKey.IsEmpty(); }

	/** "192.168.0.15:7777". 등록 전이면 빈 문자열. */
	UFUNCTION(BlueprintPure, Category = "Server")
	FString GetRegisteredAddress() const;

	static constexpr int32 DefaultGamePort = 7777;

private:
	void SendHeartbeat();
	void StopHeartbeat();
	FString GetWebServerURL() const;

	/** 로컬 어댑터 주소. 알아내지 못하면 빈 문자열. */
	static FString DetectLocalIP();

	static constexpr float HeartbeatIntervalSeconds = 10.f;

	FString ServerKey;
	FString RegisteredIP;
	int32 RegisteredPort = DefaultGamePort;
	FTimerHandle HeartbeatTimer;
};
```

- [ ] **Step 2: 구현을 만든다**

```cpp
// Fill out your copyright notice in the Description page of Project Settings.


#include "ServerRegistrySubsystem.h"

#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "IPAddress.h"
#include "SocketSubsystem.h"
#include "TimerManager.h"

#include "DataGameInstanceSubsystem.h"
#include "WebApiClient.h"

void UServerRegistrySubsystem::Deinitialize()
{
	// 정상 종료면 즉시 목록에서 빠진다. 크래시나 PIE 강제 정지는
	// 요청이 나가기 전에 끝날 수 있고, 그때는 서버의 TTL이 정리한다.
	UnregisterServer();

	Super::Deinitialize();
}

FString UServerRegistrySubsystem::GetWebServerURL() const
{
	const UGameInstance* GI = GetGameInstance();
	const UDataGameInstanceSubsystem* Auth = GI ? GI->GetSubsystem<UDataGameInstanceSubsystem>() : nullptr;
	return Auth ? Auth->WebServerURL : FString();
}

FString UServerRegistrySubsystem::DetectLocalIP()
{
	ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!Sockets)
	{
		return FString();
	}

	bool bCanBind = false;
	const TSharedPtr<FInternetAddr> Addr = Sockets->GetLocalHostAddr(*GLog, bCanBind);
	if (!Addr.IsValid() || !Addr->IsValid())
	{
		return FString();
	}

	// false = 포트를 뺀 주소만.
	return Addr->ToString(false);
}

FString UServerRegistrySubsystem::GetRegisteredAddress() const
{
	if (RegisteredIP.IsEmpty())
	{
		return FString();
	}

	return FString::Printf(TEXT("%s:%d"), *RegisteredIP, RegisteredPort);
}

void UServerRegistrySubsystem::RegisterServer(const FString& UserID, const FString& Passwd)
{
	const FString BaseUrl = GetWebServerURL();
	if (BaseUrl.IsEmpty())
	{
		OnRegisterResult.Broadcast(false, TEXT("서버 오류가 발생했습니다."));
		return;
	}

	const FString LocalIP = DetectLocalIP();
	if (LocalIP.IsEmpty())
	{
		OnRegisterResult.Broadcast(false, TEXT("이 PC의 IP를 알아내지 못했습니다."));
		return;
	}

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("user_id"), UserID);
	Body->SetStringField(TEXT("passwd"), Passwd);
	Body->SetStringField(TEXT("ip"), LocalIP);
	Body->SetNumberField(TEXT("port"), DefaultGamePort);

	TWeakObjectPtr<UServerRegistrySubsystem> WeakThis(this);

	WebApi::PostJson(BaseUrl, TEXT("/server/register"), Body,
		[WeakThis, LocalIP](bool bOk, const TSharedPtr<FJsonObject>& Json, const FString& FailReason)
		{
			UServerRegistrySubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			if (!bOk)
			{
				Self->OnRegisterResult.Broadcast(
					false, UDataGameInstanceSubsystem::ReasonToMessage(FailReason));
				return;
			}

			Json->TryGetStringField(TEXT("server_key"), Self->ServerKey);
			Self->RegisteredIP = LocalIP;
			Self->RegisteredPort = DefaultGamePort;

			if (UGameInstance* GI = Self->GetGameInstance())
			{
				GI->GetTimerManager().SetTimer(
					Self->HeartbeatTimer, Self,
					&UServerRegistrySubsystem::SendHeartbeat,
					HeartbeatIntervalSeconds, true);
			}

			const FString Address = Self->GetRegisteredAddress();
			UE_LOG(LogTemp, Log, TEXT("[Registry] 등록 완료 %s"), *Address);

			// 잘못된 어댑터가 잡혔다면 방장이 이 문구를 보고 바로 알아채야 한다.
			Self->OnRegisterResult.Broadcast(
				true, FString::Printf(TEXT("%s 로 방을 열었습니다."), *Address));
		});
}

void UServerRegistrySubsystem::SendHeartbeat()
{
	if (ServerKey.IsEmpty())
	{
		return;
	}

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("server_key"), ServerKey);

	TWeakObjectPtr<UServerRegistrySubsystem> WeakThis(this);

	WebApi::PostJson(GetWebServerURL(), TEXT("/server/heartbeat"), Body,
		[WeakThis](bool bOk, const TSharedPtr<FJsonObject>&, const FString& FailReason)
		{
			if (bOk)
			{
				return;
			}

			UServerRegistrySubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			// 등록이 이미 사라졌으면 계속 두드려도 살아나지 않는다.
			if (FailReason == TEXT("invalid_server_key"))
			{
				UE_LOG(LogTemp, Warning, TEXT("[Registry] 등록이 만료되어 하트비트를 멈춘다."));
				Self->StopHeartbeat();
				Self->ServerKey.Empty();
				Self->RegisteredIP.Empty();
			}
		});
}

void UServerRegistrySubsystem::StopHeartbeat()
{
	if (UGameInstance* GI = GetGameInstance())
	{
		GI->GetTimerManager().ClearTimer(HeartbeatTimer);
	}
}

void UServerRegistrySubsystem::UnregisterServer()
{
	if (ServerKey.IsEmpty())
	{
		return;
	}

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("server_key"), ServerKey);

	StopHeartbeat();

	// 종료 중일 수 있으므로 결과를 기다리지 않는다.
	WebApi::PostJson(GetWebServerURL(), TEXT("/server/unregister"), Body,
		[](bool, const TSharedPtr<FJsonObject>&, const FString&) {});

	ServerKey.Empty();
	RegisteredIP.Empty();
}

void UServerRegistrySubsystem::RequestServerList()
{
	TWeakObjectPtr<UServerRegistrySubsystem> WeakThis(this);

	WebApi::Get(GetWebServerURL(), TEXT("/servers"),
		[WeakThis](bool bOk, const TSharedPtr<FJsonObject>& Json, const FString&)
		{
			UServerRegistrySubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			TArray<FGameServerEntry> Entries;

			if (!bOk)
			{
				Self->OnServerListResult.Broadcast(false, Entries);
				return;
			}

			const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
			if (Json->TryGetArrayField(TEXT("servers"), Array))
			{
				for (const TSharedPtr<FJsonValue>& Value : *Array)
				{
					const TSharedPtr<FJsonObject>* Obj = nullptr;
					if (!Value->TryGetObject(Obj))
					{
						continue;
					}

					FGameServerEntry Entry;
					(*Obj)->TryGetStringField(TEXT("ip"), Entry.IP);
					(*Obj)->TryGetNumberField(TEXT("port"), Entry.Port);
					(*Obj)->TryGetStringField(TEXT("nickname"), Entry.HostNickname);
					Entries.Add(Entry);
				}
			}

			UE_LOG(LogTemp, Log, TEXT("[Registry] 서버 %d개"), Entries.Num());
			Self->OnServerListResult.Broadcast(true, Entries);
		});
}
```

- [ ] **Step 3: 컴파일한다**

```powershell
& "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" L20260713_Day03Editor Win64 Development -Project="C:\Work\Day06\L20260713_Day03\L20260713_Day03.uproject" -WaitMutex
```

Expected: 오류 없이 종료

- [ ] **Step 4: 커밋한다**

이 태스크에는 호출하는 UI가 아직 없다. 다음 태스크에서 붙인다.

```bash
git add Source/L20260713_Day03/ServerRegistrySubsystem.h Source/L20260713_Day03/ServerRegistrySubsystem.cpp
git commit -m "feat: 게임 서버 등록·하트비트·목록 조회 서브시스템 추가"
```

---

## Task 9: Title 화면의 방 열기 흐름과 접속 실패 처리

**Files:**
- Modify: `Source/L20260713_Day03/Title/TitleWidgetBase.h`
- Modify: `Source/L20260713_Day03/Title/TitleWidgetBase.cpp`

**Interfaces:**
- Consumes: Task 7의 `RequestLoginForServer`, Task 8의 `UServerRegistrySubsystem`
- Produces:
  - `void UTitleWidgetBase::FillServerIP(const FString& InAddress)` — Task 10의 `ATitlePC`가 호출한다
  - `static void UTitleWidgetBase::SplitAddress(const FString& InAddress, FString& OutHost, int32& OutPort)`

- [ ] **Step 1: 헤더를 고친다**

`class UTextBlock;` 아래에 열거형을 추가한다. 위젯 내부 상태일 뿐이라 `UENUM`으로 만들지 않는다.

```cpp
/** 로그인 결과를 누가 기다리는지 구분한다. */
enum class EPendingAction : uint8
{
	None,
	Connect,
	StartServer,
};
```

`public:` 영역의 `ShowStatus` 아래에 추가한다.

```cpp
	/** 서버 목록에서 고른 주소를 입력칸에 넣는다. TitlePC가 호출한다. */
	void FillServerIP(const FString& InAddress);
```

`private:` 영역을 아래로 바꾼다. 기존 `bool bConnectPending`은 지운다.

```cpp
private:
	/** 블루프린트 애셋을 고치지 않고 C++로 만들어 붙이는 위젯들. */
	void BuildExtraUI();

	UFUNCTION()
	void OpenSignup();

	UFUNCTION()
	void OpenServerList();

	UFUNCTION()
	void HandleLoginResult(bool bSuccess, const FString& Message);

	UFUNCTION()
	void HandleRegisterResult(bool bSuccess, const FString& Message);

	void HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver,
		ENetworkFailure::Type FailureType, const FString& ErrorString);

	void SetButtonsEnabled(bool bEnabled);

	class UDataGameInstanceSubsystem* GetAuth() const;
	class UServerRegistrySubsystem* GetRegistry() const;

	/** "192.168.0.15:7777"을 호스트와 포트로 나눈다. 포트가 없으면 7777. */
	static void SplitAddress(const FString& InAddress, FString& OutHost, int32& OutPort);

	UPROPERTY()
	TObjectPtr<UButton> SignupButton;

	UPROPERTY()
	TObjectPtr<UButton> ServerListButton;

	UPROPERTY()
	TObjectPtr<UTextBlock> StatusText;

	/** 로그인 결과를 기다리는 주체. 다른 경로의 결과에 반응하면 안 된다. */
	EPendingAction PendingAction = EPendingAction::None;

	FDelegateHandle NetworkFailureHandle;
};
```

`#include "CoreMinimal.h"` 아래에 추가한다. `ENetworkFailure::Type`이 여기에 있다.

```cpp
#include "Engine/EngineBaseTypes.h"
```

- [ ] **Step 2: include와 헬퍼를 추가한다**

`TitleWidgetBase.cpp`의 include 목록에 추가한다.

```cpp
#include "Engine/Engine.h"
#include "../ServerRegistrySubsystem.h"
```

파일 아래쪽, `SaveData()` 위에 헬퍼 세 개를 추가한다.

```cpp
UDataGameInstanceSubsystem* UTitleWidgetBase::GetAuth() const
{
	UGameInstance* GI = UGameplayStatics::GetGameInstance(GetWorld());
	return GI ? GI->GetSubsystem<UDataGameInstanceSubsystem>() : nullptr;
}

UServerRegistrySubsystem* UTitleWidgetBase::GetRegistry() const
{
	UGameInstance* GI = UGameplayStatics::GetGameInstance(GetWorld());
	return GI ? GI->GetSubsystem<UServerRegistrySubsystem>() : nullptr;
}

void UTitleWidgetBase::SplitAddress(const FString& InAddress, FString& OutHost, int32& OutPort)
{
	OutHost = InAddress;
	OutPort = UServerRegistrySubsystem::DefaultGamePort;

	FString PortPart;
	if (InAddress.Split(TEXT(":"), &OutHost, &PortPart))
	{
		const int32 Parsed = FCString::Atoi(*PortPart);
		if (Parsed > 0)
		{
			OutPort = Parsed;
		}
	}

	OutHost.TrimStartAndEndInline();
}
```

- [ ] **Step 3: 구독을 늘린다**

`NativeConstruct()`의 델리게이트 등록 블록을 아래로 바꾼다.

```cpp
	if (UDataGameInstanceSubsystem* Auth = GetAuth())
	{
		Auth->OnLoginResult.AddDynamic(this, &UTitleWidgetBase::HandleLoginResult);
	}

	if (UServerRegistrySubsystem* Registry = GetRegistry())
	{
		Registry->OnRegisterResult.AddDynamic(this, &UTitleWidgetBase::HandleRegisterResult);
	}

	// 죽은 방으로 이동하면 버튼이 잠긴 채 화면이 멈춘다. 실패를 받아 되돌린다.
	if (GEngine)
	{
		NetworkFailureHandle = GEngine->OnNetworkFailure().AddUObject(
			this, &UTitleWidgetBase::HandleNetworkFailure);
	}
```

`NativeDestruct()`의 해제 블록을 아래로 바꾼다.

```cpp
	if (UDataGameInstanceSubsystem* Auth = GetAuth())
	{
		Auth->OnLoginResult.RemoveDynamic(this, &UTitleWidgetBase::HandleLoginResult);
	}

	if (UServerRegistrySubsystem* Registry = GetRegistry())
	{
		Registry->OnRegisterResult.RemoveDynamic(this, &UTitleWidgetBase::HandleRegisterResult);
	}

	if (GEngine && NetworkFailureHandle.IsValid())
	{
		GEngine->OnNetworkFailure().Remove(NetworkFailureHandle);
		NetworkFailureHandle.Reset();
	}
```

- [ ] **Step 4: 서버 목록 버튼을 만든다**

`BuildExtraUI()`의 `SignupButton->OnClicked.AddDynamic(...)` 아래에 추가한다.

```cpp
	UTextBlock* ListLabel = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("ServerListButtonLabel"));
	ListLabel->SetText(FText::FromString(TEXT("서버 목록")));
	ListLabel->SetJustification(ETextJustify::Center);

	ServerListButton = WidgetTree->ConstructWidget<UButton>(
		UButton::StaticClass(), TEXT("ServerListButton"));
	ServerListButton->AddChild(ListLabel);

	if (UCanvasPanelSlot* ListSlot = Cast<UCanvasPanelSlot>(Root->AddChild(ServerListButton)))
	{
		ListSlot->SetAnchors(FAnchors(1.f, 1.f));
		ListSlot->SetAlignment(FVector2D(1.f, 1.f));
		ListSlot->SetPosition(FVector2D(-210.f, -40.f));
		ListSlot->SetSize(FVector2D(160.f, 48.f));
	}

	ServerListButton->OnClicked.AddDynamic(this, &UTitleWidgetBase::OpenServerList);
```

`SetButtonsEnabled()`의 `SignupButton` 블록 아래에 추가한다.

```cpp
	if (ServerListButton)
	{
		ServerListButton->SetIsEnabled(bEnabled);
	}
```

- [ ] **Step 5: `StartServer`를 로그인 → 등록 → 이동 순서로 바꾼다**

기존 `UTitleWidgetBase::StartServer()` 정의를 통째 교체한다.

```cpp
void UTitleWidgetBase::StartServer()
{
	SaveData();

	const FString ID = UserID ? UserID->GetText().ToString() : FString();
	const FString PW = Password ? Password->GetText().ToString() : FString();

	// 방장 닉네임을 목록에 실어야 하므로 로그인이 필요해졌다.
	if (ID.IsEmpty() || PW.IsEmpty())
	{
		ShowStatus(TEXT("ID와 비밀번호를 입력하세요."));
		return;
	}

	UDataGameInstanceSubsystem* Auth = GetAuth();
	if (!Auth)
	{
		ShowStatus(TEXT("서버 오류가 발생했습니다."));
		return;
	}

	// 이동이 시작되면 버튼을 잠근다. Connect가 건 접속과 겹치면 엔진이 크래시한다.
	PendingAction = EPendingAction::StartServer;
	SetButtonsEnabled(false);
	ShowStatus(TEXT("로그인 중..."));
	Auth->RequestLogin(ID, PW);
}
```

- [ ] **Step 6: `ConnectServer`가 주소를 함께 보내게 한다**

기존 `UTitleWidgetBase::ConnectServer()` 정의를 통째 교체한다.

```cpp
void UTitleWidgetBase::ConnectServer()
{
	SaveData();

	const FString ID = UserID ? UserID->GetText().ToString() : FString();
	const FString PW = Password ? Password->GetText().ToString() : FString();
	const FString Address = ServerIP ? ServerIP->GetText().ToString() : FString();

	if (ID.IsEmpty() || PW.IsEmpty())
	{
		ShowStatus(TEXT("ID와 비밀번호를 입력하세요."));
		return;
	}

	// 비어 있으면 OpenLevel이 조용히 실패해 화면에 그대로 머문다.
	if (Address.IsEmpty())
	{
		ShowStatus(TEXT("서버 IP를 입력하세요."));
		return;
	}

	UDataGameInstanceSubsystem* Auth = GetAuth();
	if (!Auth)
	{
		ShowStatus(TEXT("서버 오류가 발생했습니다."));
		return;
	}

	FString Host;
	int32 Port = 0;
	SplitAddress(Address, Host, Port);

	// 로그인과 방 존재 확인을 모두 통과해야 접속한다. 결과는 HandleLoginResult에서 받는다.
	PendingAction = EPendingAction::Connect;
	SetButtonsEnabled(false);
	ShowStatus(TEXT("로그인 중..."));
	Auth->RequestLoginForServer(ID, PW, Host, Port);
}
```

- [ ] **Step 7: 결과 처리 세 개를 바꾸고 추가한다**

기존 `UTitleWidgetBase::HandleLoginResult()` 정의를 통째 교체하고, 그 아래에 두 개를 추가한다.

```cpp
void UTitleWidgetBase::HandleLoginResult(bool bSuccess, const FString& Message)
{
	// 회원가입 화면 등 다른 경로가 부른 로그인 결과에는 반응하지 않는다.
	const EPendingAction Action = PendingAction;
	if (Action == EPendingAction::None)
	{
		return;
	}
	PendingAction = EPendingAction::None;

	if (!bSuccess)
	{
		// 실패했을 때만 버튼을 돌려준다. 성공하면 곧바로 이동하므로 잠근 채로 둔다.
		SetButtonsEnabled(true);
		ShowStatus(Message);
		return;
	}

	if (Action == EPendingAction::StartServer)
	{
		UServerRegistrySubsystem* Registry = GetRegistry();
		if (!Registry)
		{
			SetButtonsEnabled(true);
			ShowStatus(TEXT("서버 오류가 발생했습니다."));
			return;
		}

		ShowStatus(TEXT("서버 등록 중..."));
		Registry->RegisterServer(
			UserID ? UserID->GetText().ToString() : FString(),
			Password ? Password->GetText().ToString() : FString());
		return;
	}

	// 성공하면 환영 문구에 머무르지 않고 바로 접속한다.
	FString Host;
	int32 Port = 0;
	SplitAddress(ServerIP ? ServerIP->GetText().ToString() : FString(), Host, Port);

	ShowStatus(FString::Printf(TEXT("%s 접속 중..."), *Host));
	UE_LOG(LogTemp, Log, TEXT("[Title] 로그인 성공, %s 로 이동"), *Host);

	UGameplayStatics::OpenLevel(GetWorld(), FName(*Host), true, TEXT("Key=100"));
}

void UTitleWidgetBase::HandleRegisterResult(bool bSuccess, const FString& Message)
{
	// 등록된 주소를 그대로 보여준다. 가상 어댑터가 잡혔다면 여기서 드러난다.
	ShowStatus(Message);

	if (!bSuccess)
	{
		// 아무도 찾을 수 없는 방을 여느니 열지 않는다.
		SetButtonsEnabled(true);
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[Title] 등록 완료, Lobby 를 Listen 으로 연다"));

	UGameplayStatics::OpenLevel(GetWorld(), TEXT("Lobby"), true, TEXT("Listen"));
}

void UTitleWidgetBase::HandleNetworkFailure(
	UWorld* World, UNetDriver* NetDriver,
	ENetworkFailure::Type FailureType, const FString& ErrorString)
{
	UE_LOG(LogTemp, Warning, TEXT("[Title] 접속 실패 %s : %s"),
		ENetworkFailure::ToString(FailureType), *ErrorString);

	SetButtonsEnabled(true);
	ShowStatus(TEXT("서버에 접속하지 못했습니다."));
}

void UTitleWidgetBase::FillServerIP(const FString& InAddress)
{
	if (ServerIP)
	{
		ServerIP->SetText(FText::FromString(InAddress));
	}

	ShowStatus(FString::Printf(TEXT("%s 선택됨. Connect를 누르세요."), *InAddress));
}

void UTitleWidgetBase::OpenServerList()
{
	if (ATitlePC* PC = GetOwningPlayer<ATitlePC>())
	{
		PC->ShowServerListWidget();
	}
}
```

`OpenServerList`는 Task 10에서 `ATitlePC::ShowServerListWidget()`을 만든 뒤에야 컴파일된다. **Step 8은 Task 10 완료 후에 돌린다.** 순서를 지키려면 이 함수만 잠시 비워두고 Task 10에서 채워도 된다.

- [ ] **Step 8: Task 10을 마친 뒤 컴파일한다**

```powershell
& "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" L20260713_Day03Editor Win64 Development -Project="C:\Work\Day06\L20260713_Day03\L20260713_Day03.uproject" -WaitMutex
```

Expected: 오류 없이 종료

- [ ] **Step 9: 커밋한다**

```bash
git add Source/L20260713_Day03/Title/TitleWidgetBase.h Source/L20260713_Day03/Title/TitleWidgetBase.cpp
git commit -m "feat: 방을 열 때 서버를 등록하고 접속 실패를 화면에 알림"
```

---

## Task 10: 서버 목록 화면

**Files:**
- Create: `Source/L20260713_Day03/ServerListWidget.h`
- Create: `Source/L20260713_Day03/ServerListWidget.cpp`
- Modify: `Source/L20260713_Day03/Title/TitlePC.h`
- Modify: `Source/L20260713_Day03/Title/TitlePC.cpp`

**Interfaces:**
- Consumes: Task 8의 `UServerRegistrySubsystem::RequestServerList` / `OnServerListResult` / `FGameServerEntry`, Task 9의 `UTitleWidgetBase::FillServerIP`
- Produces:
  - `void ATitlePC::ShowServerListWidget()`
  - `void ATitlePC::CloseServerListWidget(const FString& SelectedAddress = FString())`
  - `void UServerListWidget::SelectServer(const FGameServerEntry& Entry)`

**한 줄 위젯을 따로 두는 이유**: `UButton::OnClicked`는 동적 델리게이트라 인자를 전달하지 못한다. 어느 줄이 눌렸는지 알려면 줄마다 자기 항목을 기억하는 위젯이 필요하다. 두 클래스는 항상 함께 바뀌므로 한 파일에 둔다.

- [ ] **Step 1: 헤더를 만든다**

```cpp
// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ServerRegistrySubsystem.h"
#include "ServerListWidget.generated.h"

class UButton;
class UScrollBox;
class UServerListWidget;
class UTextBlock;
class UVerticalBox;

/**
 * 목록의 한 줄. UButton::OnClicked는 인자를 전달하지 못하므로
 * 줄마다 위젯을 하나 두어 자기 항목을 기억하게 한다.
 */
UCLASS()
class L20260713_DAY03_API UServerRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	virtual void NativeConstruct() override;

	/** 위젯을 부모에 붙이기 전에 호출한다. */
	void Setup(const FGameServerEntry& InEntry, UServerListWidget* InOwner);

private:
	UFUNCTION()
	void HandleClicked();

	FString FormatLabel() const;

	UPROPERTY()
	TObjectPtr<UButton> RowButton;

	UPROPERTY()
	TObjectPtr<UTextBlock> RowLabel;

	TWeakObjectPtr<UServerListWidget> Owner;
	FGameServerEntry Entry;
};

/**
 * 블루프린트 애셋 없이 C++로 위젯 트리를 구성하는 서버 목록 화면.
 * 고른 주소는 Title의 입력칸으로 넘기고, 접속은 Title의 Connect가 담당한다.
 */
UCLASS()
class L20260713_DAY03_API UServerListWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	virtual void NativeConstruct() override;

	virtual void NativeDestruct() override;

	/** 한 줄이 눌렸을 때 UServerRowWidget이 부른다. */
	void SelectServer(const FGameServerEntry& Entry);

private:
	UFUNCTION()
	void HandleRefreshClicked();

	UFUNCTION()
	void HandleCloseClicked();

	UFUNCTION()
	void HandleServerList(bool bSuccess, const TArray<FGameServerEntry>& Servers);

	void RequestList();

	void ShowMessage(const FString& Message);

	UButton* MakeLabeledButton(const FName& Name, const FString& Label);

	UPROPERTY()
	TObjectPtr<UScrollBox> RowBox;

	UPROPERTY()
	TObjectPtr<UButton> RefreshButton;

	UPROPERTY()
	TObjectPtr<UButton> CloseButton;

	UPROPERTY()
	TObjectPtr<UTextBlock> StatusText;
};
```

- [ ] **Step 2: 구현을 만든다**

```cpp
// Fill out your copyright notice in the Description page of Project Settings.


#include "ServerListWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"

#include "Title/TitlePC.h"

// ---------------------------------------------------------------- 한 줄

void UServerRowWidget::Setup(const FGameServerEntry& InEntry, UServerListWidget* InOwner)
{
	Entry = InEntry;
	Owner = InOwner;

	if (RowLabel)
	{
		RowLabel->SetText(FText::FromString(FormatLabel()));
	}
}

FString UServerRowWidget::FormatLabel() const
{
	return FString::Printf(TEXT("%s의 방    %s:%d"),
		*Entry.HostNickname, *Entry.IP, Entry.Port);
}

TSharedRef<SWidget> UServerRowWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		RowButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("RowButton"));
		WidgetTree->RootWidget = RowButton;

		RowLabel = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("RowLabel"));
		RowLabel->SetText(FText::FromString(FormatLabel()));
		RowLabel->SetJustification(ETextJustify::Center);

		RowButton->AddChild(RowLabel);
	}

	return Super::RebuildWidget();
}

void UServerRowWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (RowButton)
	{
		RowButton->OnClicked.AddDynamic(this, &UServerRowWidget::HandleClicked);
	}
}

void UServerRowWidget::HandleClicked()
{
	if (UServerListWidget* List = Owner.Get())
	{
		List->SelectServer(Entry);
	}
}

// ---------------------------------------------------------------- 목록

TSharedRef<SWidget> UServerListWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
			UCanvasPanel::StaticClass(), TEXT("Root"));
		WidgetTree->RootWidget = Root;

		UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(
			UVerticalBox::StaticClass(), TEXT("Box"));

		if (UCanvasPanelSlot* BoxSlot = Cast<UCanvasPanelSlot>(Root->AddChild(Box)))
		{
			BoxSlot->SetAnchors(FAnchors(0.5f, 0.5f));
			BoxSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			BoxSlot->SetSize(FVector2D(520.f, 420.f));
		}

		UTextBlock* Header = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("HeaderText"));
		Header->SetText(FText::FromString(TEXT("서버 목록")));
		Header->SetJustification(ETextJustify::Center);

		if (UVerticalBoxSlot* HeaderSlot = Cast<UVerticalBoxSlot>(Box->AddChild(Header)))
		{
			HeaderSlot->SetHorizontalAlignment(HAlign_Fill);
			HeaderSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 16.f));
		}

		RowBox = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("RowBox"));

		if (UVerticalBoxSlot* RowBoxSlot = Cast<UVerticalBoxSlot>(Box->AddChild(RowBox)))
		{
			RowBoxSlot->SetHorizontalAlignment(HAlign_Fill);
			RowBoxSlot->SetSize(ESlateSizeRule::Fill);
			RowBoxSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 16.f));
		}

		UHorizontalBox* Buttons = WidgetTree->ConstructWidget<UHorizontalBox>(
			UHorizontalBox::StaticClass(), TEXT("Buttons"));

		if (UVerticalBoxSlot* ButtonsSlot = Cast<UVerticalBoxSlot>(Box->AddChild(Buttons)))
		{
			ButtonsSlot->SetHorizontalAlignment(HAlign_Fill);
			ButtonsSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
		}

		RefreshButton = MakeLabeledButton(TEXT("RefreshButton"), TEXT("새로고침"));
		if (UHorizontalBoxSlot* RefreshSlot = Cast<UHorizontalBoxSlot>(Buttons->AddChild(RefreshButton)))
		{
			RefreshSlot->SetSize(ESlateSizeRule::Fill);
			RefreshSlot->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f));
		}

		CloseButton = MakeLabeledButton(TEXT("CloseButton"), TEXT("닫기"));
		if (UHorizontalBoxSlot* CloseSlot = Cast<UHorizontalBoxSlot>(Buttons->AddChild(CloseButton)))
		{
			CloseSlot->SetSize(ESlateSizeRule::Fill);
		}

		StatusText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("StatusText"));
		StatusText->SetText(FText::GetEmpty());
		StatusText->SetJustification(ETextJustify::Center);

		if (UVerticalBoxSlot* StatusSlot = Cast<UVerticalBoxSlot>(Box->AddChild(StatusText)))
		{
			StatusSlot->SetHorizontalAlignment(HAlign_Fill);
		}
	}

	return Super::RebuildWidget();
}

UButton* UServerListWidget::MakeLabeledButton(const FName& Name, const FString& Label)
{
	UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);

	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), FName(*(Name.ToString() + TEXT("_Label"))));
	Text->SetText(FText::FromString(Label));
	Text->SetJustification(ETextJustify::Center);

	Button->AddChild(Text);
	return Button;
}

void UServerListWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (RefreshButton)
	{
		RefreshButton->OnClicked.AddDynamic(this, &UServerListWidget::HandleRefreshClicked);
	}

	if (CloseButton)
	{
		CloseButton->OnClicked.AddDynamic(this, &UServerListWidget::HandleCloseClicked);
	}

	if (UGameInstance* GI = GetGameInstance())
	{
		if (UServerRegistrySubsystem* Registry = GI->GetSubsystem<UServerRegistrySubsystem>())
		{
			Registry->OnServerListResult.AddDynamic(this, &UServerListWidget::HandleServerList);
		}
	}

	RequestList();
}

void UServerListWidget::NativeDestruct()
{
	// 위젯이 사라진 뒤 브로드캐스트가 와도 안전해야 한다.
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UServerRegistrySubsystem* Registry = GI->GetSubsystem<UServerRegistrySubsystem>())
		{
			Registry->OnServerListResult.RemoveDynamic(this, &UServerListWidget::HandleServerList);
		}
	}

	Super::NativeDestruct();
}

void UServerListWidget::RequestList()
{
	UGameInstance* GI = GetGameInstance();
	UServerRegistrySubsystem* Registry = GI ? GI->GetSubsystem<UServerRegistrySubsystem>() : nullptr;
	if (!Registry)
	{
		ShowMessage(TEXT("서버 오류가 발생했습니다."));
		return;
	}

	if (RefreshButton)
	{
		RefreshButton->SetIsEnabled(false);
	}

	ShowMessage(TEXT("불러오는 중..."));
	Registry->RequestServerList();
}

void UServerListWidget::HandleRefreshClicked()
{
	RequestList();
}

void UServerListWidget::HandleCloseClicked()
{
	if (ATitlePC* PC = GetOwningPlayer<ATitlePC>())
	{
		PC->CloseServerListWidget();
	}
}

void UServerListWidget::HandleServerList(bool bSuccess, const TArray<FGameServerEntry>& Servers)
{
	if (RefreshButton)
	{
		RefreshButton->SetIsEnabled(true);
	}

	if (!RowBox)
	{
		return;
	}

	RowBox->ClearChildren();

	if (!bSuccess)
	{
		ShowMessage(TEXT("목록을 받지 못했습니다."));
		return;
	}

	if (Servers.Num() == 0)
	{
		ShowMessage(TEXT("열려 있는 서버가 없습니다."));
		return;
	}

	for (const FGameServerEntry& Entry : Servers)
	{
		UServerRowWidget* Row = CreateWidget<UServerRowWidget>(
			GetOwningPlayer(), UServerRowWidget::StaticClass());
		if (!Row)
		{
			continue;
		}

		// 부모에 붙기 전에 항목을 넣어야 RebuildWidget이 문구를 만들 수 있다.
		Row->Setup(Entry, this);
		RowBox->AddChild(Row);
	}

	ShowMessage(FString::Printf(TEXT("서버 %d개"), Servers.Num()));
}

void UServerListWidget::SelectServer(const FGameServerEntry& Entry)
{
	// 포트가 기본값이면 IP만 넣는다. 사용자가 직접 치던 형식과 같게 유지한다.
	const FString Address = (Entry.Port == UServerRegistrySubsystem::DefaultGamePort)
		? Entry.IP
		: FString::Printf(TEXT("%s:%d"), *Entry.IP, Entry.Port);

	if (ATitlePC* PC = GetOwningPlayer<ATitlePC>())
	{
		PC->CloseServerListWidget(Address);
	}
}

void UServerListWidget::ShowMessage(const FString& Message)
{
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(Message));
	}
}
```

- [ ] **Step 3: `TitlePC` 헤더를 고친다**

`class UTitleWidgetBase;` 아래에 추가한다.

```cpp
class UServerListWidget;
```

`CloseSignupWidget` 선언 아래에 추가한다.

```cpp
	/** Title 화면의 서버 목록 버튼이 부른다. Title을 감추고 목록 화면을 띄운다. */
	void ShowServerListWidget();

	/** 목록 화면을 닫는다. SelectedAddress가 있으면 Title의 입력칸에 넣는다. */
	void CloseServerListWidget(const FString& SelectedAddress = FString());
```

`LoginWidgetInstance` 아래에 추가한다.

```cpp
	UPROPERTY()
	TObjectPtr<UServerListWidget> ServerListWidgetInstance;
```

- [ ] **Step 4: `TitlePC` 구현을 추가한다**

include에 추가한다.

```cpp
#include "../ServerListWidget.h"
```

`CloseSignupWidget()` 정의 아래에 추가한다.

```cpp
void ATitlePC::ShowServerListWidget()
{
	if (ServerListWidgetInstance)
	{
		return;
	}

	// 목록 위젯도 블루프린트 애셋 없이 C++ 클래스로 바로 만든다.
	ServerListWidgetInstance = CreateWidget<UServerListWidget>(this, UServerListWidget::StaticClass());
	if (!ServerListWidgetInstance)
	{
		return;
	}

	ServerListWidgetInstance->AddToViewport();

	if (TitleWidgetInstance)
	{
		TitleWidgetInstance->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ATitlePC::CloseServerListWidget(const FString& SelectedAddress)
{
	if (ServerListWidgetInstance)
	{
		ServerListWidgetInstance->RemoveFromParent();
		ServerListWidgetInstance = nullptr;
	}

	if (TitleWidgetInstance)
	{
		TitleWidgetInstance->SetVisibility(ESlateVisibility::Visible);

		if (!SelectedAddress.IsEmpty())
		{
			TitleWidgetInstance->FillServerIP(SelectedAddress);
		}
	}
}
```

- [ ] **Step 5: 컴파일한다**

Task 9의 `OpenServerList`가 여기서 만든 함수를 부르므로 이제 통과해야 한다.

```powershell
& "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" L20260713_Day03Editor Win64 Development -Project="C:\Work\Day06\L20260713_Day03\L20260713_Day03.uproject" -WaitMutex
```

Expected: 오류 없이 종료

- [ ] **Step 6: 한 PC에서 전체 흐름을 확인한다**

웹 서버를 켜고 `Config/DefaultGame.ini`는 `127.0.0.1:5000`으로 둔다. 에디터에서 Title 맵을 열고 **Number of Players = 2, Net Mode = Play Standalone**으로 PIE를 실행한다.

1. 1번 창: ID/PW 입력 → StartServer
   - 기대: `"<IP>:7777 로 방을 열었습니다."`가 뜨고 Lobby로 이동
2. 2번 창: 서버 목록 버튼
   - 기대: `"<닉네임>의 방    <IP>:7777"` 한 줄이 보인다
3. 그 줄 클릭
   - 기대: 목록이 닫히고 Title의 ServerIP 칸이 채워지며 `"… 선택됨. Connect를 누르세요."`
4. ID/PW 입력 → Connect
   - 기대: Lobby에 접속된다
5. 2번 창에서 ServerIP를 `203.0.113.99`로 바꾸고 Connect
   - 기대: `"해당 서버를 찾을 수 없습니다."`가 뜨고 버튼이 다시 활성화된다
6. 1번 창(서버)을 닫고 2번 창에서 서버 목록 → 새로고침을 30초 뒤에 누른다
   - 기대: `"열려 있는 서버가 없습니다."`

- [ ] **Step 7: 커밋한다**

```bash
git add Source/L20260713_Day03/ServerListWidget.h Source/L20260713_Day03/ServerListWidget.cpp Source/L20260713_Day03/Title/TitlePC.h Source/L20260713_Day03/Title/TitlePC.cpp
git commit -m "feat: 열려 있는 서버 목록을 보고 골라서 접속하는 화면 추가"
```

---

## Task 11: README

**Files:**
- Create: `README.md`

**Interfaces:**
- Consumes: 앞선 모든 태스크
- Produces: 없음 (문서)

- [ ] **Step 1: `README.md`를 만든다**

```markdown
# L20260713_Day03

언리얼 클라이언트와 Python 웹 서버로 로그인 · 회원가입 · 방 목록을 다루는 실습 프로젝트.

## 구성

| 구성 요소 | 위치 | 역할 |
|---|---|---|
| 웹 서버 | `Server/app.py` | 계정 인증, 열려 있는 방 목록 관리 |
| 언리얼 | `Source/L20260713_Day03/` | 게임 클라이언트 겸 리슨 서버 |

웹 서버는 **방 목록 관리자일 뿐 게임 트래픽의 경유지가 아니다.** 클라이언트는 웹 서버에서 방 주소를 받은 뒤, 그 주소의 언리얼 서버에 직접 접속한다.

## 웹 서버 실행

1. MySQL을 켜고 스키마를 적용한다.

   ```bash
   mysql -u root -p < Server/schema.sql
   ```

2. 패키지를 설치한다.

   ```bash
   pip install -r Server/requirements.txt
   ```

3. 서버를 띄운다. `0.0.0.0:5000`으로 열리므로 다른 PC에서도 접속할 수 있다.

   ```bash
   python Server/app.py
   ```

4. API가 제대로 도는지 확인한다. TTL 검증 때문에 40초쯤 걸린다.

   ```bash
   python Server/test_api.py
   ```

DB 접속 정보는 `Server/app.py` 상단의 `DB_HOST` ~ `DB_NAME`에 있다.

## 웹 서버 주소 바꾸기

언리얼 쪽 기본값은 `http://127.0.0.1:5000`이다. **웹 서버와 게임이 서로 다른 PC에 있으면 반드시 바꿔야 한다.** 그대로 두면 게임이 자기 자신을 보게 되어 로그인조차 되지 않는다.

`Config/DefaultGame.ini`에서 고친다.

```ini
[/Script/L20260713_Day03.DataGameInstanceSubsystem]
WebServerURL=http://192.168.0.10:5000
```

`192.168.0.10` 자리에 **웹 서버를 돌리는 PC의 IP**를 넣는다. 게임을 실행하는 모든 PC의 ini를 같은 값으로 맞춰야 한다.

웹 서버 PC의 IP는 그 PC에서 확인한다.

```
ipconfig
```

출력에서 실제로 쓰는 어댑터(보통 `이더넷 어댑터` 또는 `Wi-Fi`)의 `IPv4 주소`를 본다. `VMware`, `Hyper-V`, `VirtualBox`, VPN 어댑터의 주소가 아니어야 한다.

웹 서버와 게임을 **한 PC에서 모두 돌린다면 `127.0.0.1` 그대로 두면 된다.**

ini를 고친 뒤에는 에디터를 다시 시작한다.

## 방화벽

LAN에서 함께 플레이하려면 구멍이 두 개 필요하다.

| 대상 | 프로토콜 · 포트 | 어느 PC |
|---|---|---|
| 웹 서버 | TCP 5000 | 웹 서버를 돌리는 PC |
| 언리얼 리슨 서버 | UDP 7777 | 방을 여는 PC |

UDP 7777이 막히면 **목록에는 방이 보이는데 접속만 안 되는** 증상이 난다. 윈도우 방화벽은 게임을 처음 실행할 때 허용 여부를 묻는데, 이때 거절했다면 `Windows Defender 방화벽 > 앱 허용`에서 다시 켠다.

## 동작 확인

PC A(웹 서버 + 방장)와 PC B(참가자)를 가정한다.

1. PC A에서 웹 서버를 실행하고, A와 B의 `DefaultGame.ini`에 A의 IP를 적는다.
2. PC A에서 게임 실행 → ID/PW 입력 → `StartServer`
   → **상태 문구에 뜬 IP가 실제 PC A의 IP인지 확인한다.**
3. PC B에서 게임 실행 → `서버 목록` → A의 방이 닉네임과 함께 보이는지 확인.
4. 그 줄을 누르면 IP 칸이 채워진다 → ID/PW 입력 → `Connect` → 접속되는지 확인.
5. PC A의 게임을 종료하고, PC B에서 목록을 새로고침 → 30초 안에 사라지는지 확인.
6. PC B에서 존재하지 않는 IP를 직접 입력하고 `Connect`
   → `해당 서버를 찾을 수 없습니다`가 뜨는지 확인.

## 문제 해결

**방을 열었는데 등록된 IP가 이상하다** (`192.168.56.1`, `172.x.x.x` 등)

VMware · Hyper-V · VirtualBox · VPN 어댑터가 먼저 잡힌 경우다. 언리얼이 어느 어댑터가 맞는지 자동으로 판별할 방법은 없다. `ipconfig`로 실제 주소를 확인하고, 해당 가상 어댑터를 `네트워크 연결`에서 사용 안 함으로 돌린 뒤 게임을 다시 실행한다.

**로그인이 안 된다 / "서버에 연결할 수 없습니다"**

1. 웹 서버가 떠 있는지 확인한다.
2. `Config/DefaultGame.ini`의 `WebServerURL`이 웹 서버 PC의 IP인지 확인한다.
3. 웹 서버 PC의 방화벽에서 TCP 5000이 열려 있는지 확인한다.
4. 다른 PC에서 브라우저로 `http://<웹서버IP>:5000/servers`를 열어본다. JSON이 보이면 네트워크는 정상이다.

**방이 목록에 뜨지 않는다**

방을 연 PC와 목록을 보는 PC의 `WebServerURL`이 같은 값인지 확인한다. 서로 다른 웹 서버를 보고 있으면 목록이 공유되지 않는다.

**목록에 접속되지 않는 방이 남아 있다**

하트비트가 끊긴 방은 최대 30초 뒤에 사라진다. 새로고침을 다시 눌러본다.

**목록에는 보이는데 접속만 안 된다**

방을 연 PC의 방화벽에서 UDP 7777이 막혀 있을 가능성이 높다.

## 알려진 한계

- 통신은 평문 HTTP다. 비밀번호가 네트워크에 그대로 흐른다. 실습 범위로 수용한 것이며 실서비스에는 쓸 수 없다.
- 검증과 접속 사이에 방이 죽으면 접속에 실패한다. 웹 서버가 게임 접속 경로에 없는 구조에서는 없앨 수 없다.
- 게임 포트는 7777로 고정이다. 한 PC에서 방을 두 개 열 수 없다.
- 인터넷 너머 플레이는 포트포워딩이 별도로 필요하다.

## 설계 문서

- 설계: `docs/superpowers/specs/2026-08-27-server-registry-design.md`
- 구현 계획: `docs/superpowers/plans/2026-08-27-server-registry.md`
```

- [ ] **Step 2: 문서대로 따라가지는지 확인한다**

README의 "웹 서버 실행" 1–4번을 그대로 실행한다.

Expected: 4번 `python Server/test_api.py`가 `전체 통과`로 끝난다. 명령이 하나라도 틀렸으면 README를 고친다.

- [ ] **Step 3: 커밋한다**

```bash
git add README.md
git commit -m "docs: 서버 실행·주소 설정·방화벽 안내 README 추가"
```

---

## 완료 확인

모든 태스크를 마친 뒤 아래를 순서대로 확인한다.

- [ ] `python Server/test_api.py` → 15개 케이스 전부 PASS
- [ ] 언리얼 빌드 → 오류 없음
- [ ] Task 10 Step 6의 6단계 수동 확인 → 전부 기대대로
- [ ] `git status` → 계획에 없는 변경 사항이 남아 있지 않음
- [ ] `git log --oneline` → 태스크별 커밋 11개가 순서대로 보임

## Self-Review 결과

**스펙 대응 확인**

| 스펙 섹션 | 담당 태스크 |
|---|---|
| 4. 데이터 모델 | Task 1 |
| 5. `/server/register` | Task 1 |
| 5. `GET /servers` | Task 2 |
| 5. `/login` 확장 | Task 3 |
| 5. `/server/heartbeat`, `/server/unregister` | Task 4 |
| 4. TTL 정리 | Task 1 구현 · Task 5 검증 |
| 6. WebApiClient, Build.cs | Task 6 |
| 6. config화, ReasonToMessage 확장 | Task 6·7 |
| 6. ServerRegistrySubsystem, IP 탐지, 하트비트 | Task 8 |
| 7. StartServer · ConnectServer · EPendingAction · 접속 실패 | Task 9 |
| 7. 서버 목록 화면 | Task 10 |
| 8. DefaultGame.ini | Task 7 |
| 10. 테스트 | Task 1–5, Task 10 Step 6 |
| 11. README | Task 11 |

빠진 스펙 항목 없음.

**태스크 간 이름 일치 확인**

- `find_user`, `delete_stale_servers`, `SERVER_TTL_SECONDS`, `DEFAULT_GAME_PORT` — Task 1에서 정의, Task 2·3·4에서 사용. 일치.
- `WebApi::PostJson`, `WebApi::Get` — Task 6에서 정의, Task 7·8에서 사용. 일치.
- `UDataGameInstanceSubsystem::ReasonToMessage` — Task 6에서 public으로 올림, Task 8에서 사용. 일치.
- `RequestLoginForServer` — Task 7에서 정의, Task 9에서 사용. 일치.
- `UServerRegistrySubsystem::DefaultGamePort` — Task 8에서 정의, Task 9(`SplitAddress`)·Task 10(`SelectServer`)에서 사용. 일치.
- `FGameServerEntry`, `OnServerListResult`, `RequestServerList` — Task 8에서 정의, Task 10에서 사용. 일치.
- `UTitleWidgetBase::FillServerIP` — Task 9에서 정의, Task 10의 `CloseServerListWidget`에서 사용. 일치.
- `ATitlePC::ShowServerListWidget` / `CloseServerListWidget` — Task 10에서 정의, Task 9의 `OpenServerList`·Task 10의 위젯에서 사용. **Task 9와 10 사이에 순환 의존이 있어 Task 9 Step 8(컴파일)을 Task 10 이후로 미뤘다.** 각 태스크 안에 명시했다.

**Placeholder 확인**: "TBD", "적절히 처리", "위와 유사" 없음. 모든 코드 단계에 실제 코드가 들어 있다.
