# 로그인 · 회원가입 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 언리얼 C++ 클라이언트가 Python Flask 서버를 거쳐 MySQL에 회원을 등록하고 로그인한다.

**Architecture:** 3계층. 언리얼은 HTTP/JSON으로 Flask에만 말을 걸고, Flask만 pymysql로 MySQL에 접근한다. 클라이언트에는 DB 자격증명이 들어가지 않는다. 언리얼 쪽 인증 상태와 요청은 기존 `UDataGameInstanceSubsystem`이 소유하고, 로그인 UI는 블루프린트 애셋 없이 C++로 위젯 트리를 구성한다.

**Tech Stack:** Python 3.14 · Flask 3.1 · PyMySQL · MySQL 8 · Unreal Engine 5.8 (HTTP, Json 모듈)

**Spec:** `docs/superpowers/specs/2026-08-26-login-signup-design.md`

## Global Constraints

- 언리얼 쪽 서버 호출 코드는 **전부 C++**로 작성한다. 블루프린트 노드로 HTTP를 부르지 않는다.
- 로그인 UI는 **블루프린트 애셋을 만들지 않는다.** `RebuildWidget()`에서 위젯 트리를 코드로 구성한다.
- 클라이언트는 MySQL에 직접 접근하지 않는다. DB 자격증명과 SQL은 `Server/app.py`에만 존재한다.
- 비밀번호는 `hashlib.sha256(passwd.encode("utf-8")).hexdigest()` 결과(64자)만 저장한다. 평문 저장 금지.
- 모든 SQL은 파라미터 바인딩(`%s`)을 쓴다. 문자열 포매팅으로 SQL을 만들지 않는다.
- DB 접속: `localhost:3306` / `root` / `1234567890` / `logindata` / charset `utf8mb4`.
- 서버 바인딩: `0.0.0.0:5000`. 클라이언트 기본 URL: `http://127.0.0.1:5000`.
- 실패 응답 본문은 항상 `{"result": "fail", "reason": "<code>"}`. reason 코드는 `bad_request` / `duplicate_id` / `invalid_login` / `server_error` 넷뿐이다.
- `UTitleWidgetBase`(`Source/L20260713_Day03/Title/TitleWidgetBase.h`, `.cpp`)는 **수정하지 않는다.**

## Spec Deviation

스펙 6.1은 `HTTP`, `Json`, `JsonUtilities` 세 모듈을 추가하라고 적었다. 이 계획은 **`JsonUtilities`를 뺀다.** `JsonUtilities`는 USTRUCT ↔ JSON 자동 변환용인데 이 구현은 `FJsonObject`를 직접 다루므로 쓰지 않는다. 쓰지 않는 의존성은 추가하지 않는다.

---

## File Structure

| 파일 | 책임 |
|---|---|
| `Server/requirements.txt` | 파이썬 의존성 목록 |
| `Server/schema.sql` | `logindata.users` 테이블 DDL |
| `Server/app.py` | Flask 앱 — 설정 상수, DB 커넥션 헬퍼, 해싱, `/signup`, `/login` |
| `Server/test_api.py` | 기동된 서버를 상대로 4개 케이스를 순서대로 실행하는 통합 검증 스크립트 |
| `.gitignore` | `__pycache__/` 추가 (수정) |
| `Source/L20260713_Day03/L20260713_Day03.Build.cs` | `HTTP`, `Json` 모듈 의존성 추가 (수정) |
| `Source/L20260713_Day03/DataGameInstanceSubsystem.h` / `.cpp` | 인증 상태 보관 + HTTP 요청/응답 처리 (수정) |
| `Source/L20260713_Day03/Title/LoginWidget.h` / `.cpp` | C++ 전용 로그인·회원가입 위젯 (신규) |
| `Source/L20260713_Day03/Title/TitlePC.h` / `.cpp` | 로그인 화면 → Title 화면 전환 (수정) |

`app.py`는 단일 책임(인증 HTTP 서비스)이고 120줄 남짓이므로 쪼개지 않는다.

## 검증 방식에 대한 참고

이 프로젝트에는 언리얼 자동화 테스트 인프라가 없다. 서버(Task 1–3)는 실제 HTTP를 때리는 스크립트로 TDD를 돌리고, 언리얼(Task 4–7)은 **컴파일 + 지정된 로그 출력 확인**으로 검증한다. 각 언리얼 태스크에 확인할 로그 문자열을 명시해두었다.

컴파일 명령은 모든 언리얼 태스크에서 동일하다:

```bash
"C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" \
  L20260713_Day03Editor Win64 Development \
  -Project="C:\Work\Day06\L20260713_Day03\L20260713_Day03.uproject" -WaitMutex
```

---

### Task 1: 서버 환경 준비와 스키마

**Files:**
- Create: `Server/requirements.txt`
- Create: `Server/schema.sql`
- Modify: `.gitignore` (끝에 한 줄 추가)

**Interfaces:**
- Consumes: 없음
- Produces: `logindata.users` 테이블 — 컬럼 `idx`(INT AI PK), `user_id`(VARCHAR(32) UNIQUE), `passwd`(CHAR(64)), `nickname`(VARCHAR(32)), `level`(INT DEFAULT 1). Task 2·3의 SQL이 이 컬럼 이름에 의존한다.

- [ ] **Step 1: `Server/requirements.txt` 작성**

```
flask>=3.1
pymysql>=1.1
requests>=2.32
```

세 패키지 모두 순수 파이썬이라 3.14에서 별도 빌드 없이 설치된다. 정확한 버전을 고정하지 않는
이유는 잘못된 핀 하나가 설치 단계 전체를 막기 때문이다. 하한만 잡는다.

- [ ] **Step 2: `Server/schema.sql` 작성**

```sql
CREATE DATABASE IF NOT EXISTS logindata
  DEFAULT CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci;

USE logindata;

CREATE TABLE IF NOT EXISTS users (
  idx      INT AUTO_INCREMENT PRIMARY KEY,
  user_id  VARCHAR(32) NOT NULL UNIQUE,
  passwd   CHAR(64)    NOT NULL,
  nickname VARCHAR(32) NOT NULL,
  level    INT         NOT NULL DEFAULT 1
);
```

- [ ] **Step 3: `.gitignore` 끝에 추가**

```
# Python
__pycache__/
```

- [ ] **Step 4: 의존성 설치**

Run: `python -m pip install -r Server/requirements.txt`
Expected: 마지막 줄이 `Successfully installed flask-… pymysql-… requests-…` (이미 있으면 `Requirement already satisfied`). 확인:

```bash
python -c "import flask, pymysql, requests; print(flask.__version__, pymysql.__version__, requests.__version__)"
```
Expected: 세 버전이 한 줄로 출력된다.

- [ ] **Step 5: 스키마 적용**

`mysql` CLI는 PATH에 없다. 아래 파이썬 한 줄로 적용한다 — Workbench를 열지 않아도 되고 결과를 바로 확인할 수 있다.

```bash
python -c "import pymysql; c=pymysql.connect(host='localhost',port=3306,user='root',password='1234567890',charset='utf8mb4'); [c.cursor().execute(s) for s in open('Server/schema.sql',encoding='utf-8').read().split(';') if s.strip()]; c.commit(); print('schema applied')"
```

Expected: `schema applied`

MySQL Workbench에서 `Server/schema.sql`을 열어 실행해도 결과는 같다.

- [ ] **Step 6: 테이블 구조 확인**

```bash
python -c "import pymysql; c=pymysql.connect(host='localhost',port=3306,user='root',password='1234567890',database='logindata',charset='utf8mb4'); cur=c.cursor(); cur.execute('DESCRIBE users'); [print(r) for r in cur.fetchall()]"
```

Expected: 5개 행이 출력되고 각각 `idx`, `user_id`, `passwd`, `nickname`, `level`로 시작한다. `user_id` 행에 `UNI`, `passwd` 행에 `char(64)`가 보여야 한다.

- [ ] **Step 7: Commit**

```bash
git add Server/requirements.txt Server/schema.sql .gitignore
git commit -m "feat: 로그인 서버 스키마와 의존성 추가"
```

---

### Task 2: /signup 엔드포인트

**Files:**
- Create: `Server/test_api.py`
- Create: `Server/app.py`

**Interfaces:**
- Consumes: Task 1의 `logindata.users` 테이블
- Produces:
  - `POST /signup` — 요청 `{"user_id": str, "passwd": str, "nickname": str}`, 성공 `200 {"result":"ok"}`, 실패 `400 bad_request` / `409 duplicate_id` / `500 server_error`
  - `app.py`의 헬퍼: `get_connection()`, `hash_password(raw: str) -> str`, `fail(reason: str, status: int)`
  - `test_api.py`의 헬퍼: `check(name: str, condition: bool, detail: str = "")` — Task 3이 그대로 재사용한다

- [ ] **Step 1: 실패하는 테스트 작성 — `Server/test_api.py`**

```python
"""기동된 서버를 상대로 인증 API를 검증한다.

사용법:
    1. python Server/app.py   (다른 터미널에서 계속 실행)
    2. python Server/test_api.py

케이스는 순서대로 실행해야 한다. 2번 이후는 1번이 만든 계정을 전제하므로
1번이 실패하면 즉시 중단한다.
"""

import sys
import time

import requests

BASE = "http://127.0.0.1:5000"

SUFFIX = str(int(time.time()))
USER_ID = "test_" + SUFFIX
PASSWD = "pw1234"
WRONG_PASSWD = "pw9999"
NICKNAME = "테스트닉"

failures = []


def check(name, condition, detail=""):
    if condition:
        print("PASS  " + name)
    else:
        print("FAIL  " + name + ("  |  " + detail if detail else ""))
        failures.append(name)
    return condition


def post(path, payload):
    return requests.post(BASE + path, json=payload, timeout=10)


def case1_signup_new():
    r = post("/signup", {"user_id": USER_ID, "passwd": PASSWD, "nickname": NICKNAME})
    ok = r.status_code == 200 and r.json().get("result") == "ok"
    return check("1. 신규 ID 회원가입", ok,
                 "status=%d body=%s" % (r.status_code, r.text))


def case2_signup_duplicate():
    r = post("/signup", {"user_id": USER_ID, "passwd": PASSWD, "nickname": NICKNAME})
    ok = r.status_code == 409 and r.json().get("reason") == "duplicate_id"
    check("2. 같은 ID 재가입 거부", ok,
          "status=%d body=%s" % (r.status_code, r.text))


def main():
    print("대상 서버: " + BASE)
    print("테스트 계정: " + USER_ID)
    print("-" * 48)

    if not case1_signup_new():
        print("-" * 48)
        print("1번이 실패해 나머지 케이스를 건너뛴다.")
        sys.exit(1)

    case2_signup_duplicate()

    print("-" * 48)
    if failures:
        print("실패 %d건: %s" % (len(failures), ", ".join(failures)))
        sys.exit(1)
    print("전체 통과")


if __name__ == "__main__":
    main()
```

- [ ] **Step 2: 테스트를 돌려 실패를 확인**

Run: `python Server/test_api.py`
Expected: 서버가 없으므로 `requests.exceptions.ConnectionError`로 죽는다. 아직 `app.py`가 없다는 뜻이다.

- [ ] **Step 3: `Server/app.py` 작성 — 설정, 헬퍼, /signup**

```python
"""로그인 · 회원가입 HTTP API.

이 파일만 MySQL에 접근한다. 언리얼 클라이언트는 HTTP로만 말을 건다.
"""

import hashlib

import pymysql
from flask import Flask, jsonify, request

DB_HOST = "localhost"
DB_PORT = 3306
DB_USER = "root"
DB_PASSWORD = "1234567890"
DB_NAME = "logindata"
DB_CHARSET = "utf8mb4"

SERVER_HOST = "0.0.0.0"
SERVER_PORT = 5000

app = Flask(__name__)
app.json.ensure_ascii = False


def get_connection():
    return pymysql.connect(
        host=DB_HOST,
        port=DB_PORT,
        user=DB_USER,
        password=DB_PASSWORD,
        database=DB_NAME,
        charset=DB_CHARSET,
        cursorclass=pymysql.cursors.DictCursor,
    )


def hash_password(raw):
    return hashlib.sha256(raw.encode("utf-8")).hexdigest()


def fail(reason, status):
    return jsonify({"result": "fail", "reason": reason}), status


@app.post("/signup")
def signup():
    try:
        body = request.get_json(silent=True) or {}
        user_id = (body.get("user_id") or "").strip()
        passwd = body.get("passwd") or ""
        nickname = (body.get("nickname") or "").strip()

        if not user_id or not passwd or not nickname:
            return fail("bad_request", 400)

        conn = get_connection()
        try:
            with conn.cursor() as cur:
                cur.execute(
                    "INSERT INTO users (user_id, passwd, nickname, level)"
                    " VALUES (%s, %s, %s, 1)",
                    (user_id, hash_password(passwd), nickname),
                )
            conn.commit()
        except pymysql.err.IntegrityError:
            return fail("duplicate_id", 409)
        finally:
            conn.close()

        return jsonify({"result": "ok"})
    except Exception:
        app.logger.exception("signup failed")
        return fail("server_error", 500)


if __name__ == "__main__":
    app.run(host=SERVER_HOST, port=SERVER_PORT)
```

- [ ] **Step 4: 서버를 띄우고 테스트가 통과하는지 확인**

터미널 A: `python Server/app.py`
Expected: `Running on http://0.0.0.0:5000`

터미널 B: `python Server/test_api.py`
Expected:
```
PASS  1. 신규 ID 회원가입
PASS  2. 같은 ID 재가입 거부
전체 통과
```

- [ ] **Step 5: 저장된 비밀번호가 해시인지 확인**

```bash
python -c "import pymysql; c=pymysql.connect(host='localhost',port=3306,user='root',password='1234567890',database='logindata',charset='utf8mb4'); cur=c.cursor(); cur.execute('SELECT user_id, passwd, nickname FROM users ORDER BY idx DESC LIMIT 1'); r=cur.fetchone(); print(r); print('해시 길이:', len(r[1]))"
```

Expected: `해시 길이: 64`가 출력되고, 닉네임이 `테스트닉`으로 깨지지 않고 보인다. `passwd` 값이 `pw1234`가 아니어야 한다.

- [ ] **Step 6: Commit**

```bash
git add Server/app.py Server/test_api.py
git commit -m "feat: 회원가입 API 추가"
```

---

### Task 3: /login 엔드포인트

**Files:**
- Modify: `Server/test_api.py` (케이스 3·4 추가, `main()` 수정)
- Modify: `Server/app.py` (`/login` 라우트 추가)

**Interfaces:**
- Consumes: Task 2의 `get_connection()`, `hash_password()`, `fail()`, `check()`, `post()`
- Produces: `POST /login` — 요청 `{"user_id": str, "passwd": str}`, 성공 `200 {"result":"ok","nickname":str,"level":int}`, 실패 `400 bad_request` / `401 invalid_login` / `500 server_error`

- [ ] **Step 1: 실패하는 테스트 추가 — `Server/test_api.py`의 `case2_signup_duplicate()` 아래에 삽입**

```python
def case3_login_ok():
    r = post("/login", {"user_id": USER_ID, "passwd": PASSWD})
    body = r.json() if r.status_code == 200 else {}
    ok = (
        r.status_code == 200
        and body.get("result") == "ok"
        and body.get("nickname") == NICKNAME
        and body.get("level") == 1
    )
    check("3. 올바른 비밀번호로 로그인", ok,
          "status=%d body=%s" % (r.status_code, r.text))


def case4_login_wrong_password():
    r = post("/login", {"user_id": USER_ID, "passwd": WRONG_PASSWD})
    ok = r.status_code == 401 and r.json().get("reason") == "invalid_login"
    check("4. 틀린 비밀번호 거부", ok,
          "status=%d body=%s" % (r.status_code, r.text))
```

- [ ] **Step 2: `main()`에서 새 케이스를 호출하도록 수정**

`case2_signup_duplicate()` 호출 바로 아래 두 줄을 추가한다.

```python
    case2_signup_duplicate()
    case3_login_ok()
    case4_login_wrong_password()
```

- [ ] **Step 3: 테스트를 돌려 3·4번이 실패하는지 확인**

Run (서버는 계속 떠 있는 상태): `python Server/test_api.py`
Expected: 1·2번 PASS, 3·4번 FAIL. 실패 detail에 `status=404`가 보인다 — `/login` 라우트가 없기 때문이다.

- [ ] **Step 4: `Server/app.py`에 `/login` 추가 — `signup()` 함수와 `if __name__` 블록 사이에 삽입**

```python
@app.post("/login")
def login():
    try:
        body = request.get_json(silent=True) or {}
        user_id = (body.get("user_id") or "").strip()
        passwd = body.get("passwd") or ""

        if not user_id or not passwd:
            return fail("bad_request", 400)

        conn = get_connection()
        try:
            with conn.cursor() as cur:
                cur.execute(
                    "SELECT nickname, level FROM users"
                    " WHERE user_id = %s AND passwd = %s",
                    (user_id, hash_password(passwd)),
                )
                row = cur.fetchone()
        finally:
            conn.close()

        if row is None:
            return fail("invalid_login", 401)

        return jsonify({
            "result": "ok",
            "nickname": row["nickname"],
            "level": row["level"],
        })
    except Exception:
        app.logger.exception("login failed")
        return fail("server_error", 500)
```

- [ ] **Step 5: 서버를 재시작하고 테스트가 전부 통과하는지 확인**

터미널 A에서 `Ctrl+C` 후 `python Server/app.py`
터미널 B: `python Server/test_api.py`
Expected:
```
PASS  1. 신규 ID 회원가입
PASS  2. 같은 ID 재가입 거부
PASS  3. 올바른 비밀번호로 로그인
PASS  4. 틀린 비밀번호 거부
전체 통과
```

종료 코드가 0인지 확인: `echo $?` → `0`

- [ ] **Step 6: Commit**

```bash
git add Server/app.py Server/test_api.py
git commit -m "feat: 로그인 API 추가"
```

---

### Task 4: 언리얼 인증 서브시스템

**Files:**
- Modify: `Source/L20260713_Day03/L20260713_Day03.Build.cs`
- Modify: `Source/L20260713_Day03/DataGameInstanceSubsystem.h`
- Modify: `Source/L20260713_Day03/DataGameInstanceSubsystem.cpp`

**Interfaces:**
- Consumes: Task 2·3의 `/signup`, `/login` 엔드포인트
- Produces (Task 5·6이 이 이름들에 의존한다):
  - `FOnAuthResult` — `DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnAuthResult, bool, bSuccess, const FString&, Message)`
  - `UDataGameInstanceSubsystem::OnLoginResult` / `OnSignupResult` (둘 다 `FOnAuthResult`)
  - `void RequestLogin(const FString& InID, const FString& InPW)`
  - `void RequestSignup(const FString& InID, const FString& InPW, const FString& InNickname)`
  - 읽기 전용 상태: `FString Nickname`, `int32 Level`, `bool bIsLoggedIn`

이 태스크의 런타임 동작은 UI가 없어 여기서 확인할 수 없다. 여기서는 **컴파일과 링크**를 검증하고, 실제 통신은 Task 6에서 확인한다. HTTP 모듈 링크 실패가 이 태스크의 진짜 위험이다.

- [ ] **Step 1: `Build.cs`에 모듈 추가**

`PublicDependencyModuleNames.AddRange` 배열의 `"UMG"` 뒤에 두 줄을 추가한다.

```csharp
		PublicDependencyModuleNames.AddRange(new string[] { 
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
            "EnhancedInput",
            "AnimGraphRuntime",
			"UMG",
			"HTTP",
			"Json"

        });
```

- [ ] **Step 2: `DataGameInstanceSubsystem.h` 전체를 교체**

```cpp
// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "DataGameInstanceSubsystem.generated.h"

class FJsonObject;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnAuthResult, bool, bSuccess, const FString&, Message);

/**
 * 
 */
UCLASS()
class L20260713_DAY03_API UDataGameInstanceSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	virtual void Deinitialize() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Data")
	FString UserID;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Data")
	FString Password;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Data")
	FString ServerIP;

	/** 로그인 웹 서버 주소. 게임 서버(ServerIP)와는 다른 것이다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Auth")
	FString WebServerURL = TEXT("http://127.0.0.1:5000");

	UPROPERTY(BlueprintReadOnly, Category = "Auth")
	FString Nickname;

	UPROPERTY(BlueprintReadOnly, Category = "Auth")
	int32 Level = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Auth")
	bool bIsLoggedIn = false;

	UPROPERTY(BlueprintAssignable, Category = "Auth")
	FOnAuthResult OnLoginResult;

	UPROPERTY(BlueprintAssignable, Category = "Auth")
	FOnAuthResult OnSignupResult;

	UFUNCTION(BlueprintCallable, Category = "Auth")
	void RequestLogin(const FString& InID, const FString& InPW);

	UFUNCTION(BlueprintCallable, Category = "Auth")
	void RequestSignup(const FString& InID, const FString& InPW, const FString& InNickname);

private:
	/** 요청 하나가 끝나기 전에 다음 요청이 나가는 것을 막는다. */
	bool bRequestInFlight = false;

	void SendJsonRequest(
		const FString& Endpoint,
		const TSharedRef<FJsonObject>& Body,
		TFunction<void(bool bOk, const TSharedPtr<FJsonObject>& Json, const FString& FailReason)> OnComplete);

	static FString ReasonToMessage(const FString& Reason);
};
```

- [ ] **Step 3: `DataGameInstanceSubsystem.cpp` 전체를 교체**

```cpp
// Fill out your copyright notice in the Description page of Project Settings.


#include "DataGameInstanceSubsystem.h"

#include "HttpModule.h"
#include "Dom/JsonObject.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

void UDataGameInstanceSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
}

void UDataGameInstanceSubsystem::Deinitialize()
{
}

FString UDataGameInstanceSubsystem::ReasonToMessage(const FString& Reason)
{
	if (Reason == TEXT("duplicate_id"))
	{
		return TEXT("이미 사용 중인 ID입니다.");
	}
	if (Reason == TEXT("invalid_login"))
	{
		return TEXT("ID 또는 비밀번호가 올바르지 않습니다.");
	}
	if (Reason == TEXT("bad_request"))
	{
		return TEXT("입력값을 확인해 주세요.");
	}
	if (Reason == TEXT("connection_failed"))
	{
		return TEXT("서버에 연결할 수 없습니다.");
	}
	return TEXT("서버 오류가 발생했습니다.");
}

void UDataGameInstanceSubsystem::SendJsonRequest(
	const FString& Endpoint,
	const TSharedRef<FJsonObject>& Body,
	TFunction<void(bool, const TSharedPtr<FJsonObject>&, const FString&)> OnComplete)
{
	FString Payload;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Payload);
	FJsonSerializer::Serialize(Body, Writer);

	const FString Url = WebServerURL + Endpoint;
	UE_LOG(LogTemp, Log, TEXT("[Auth] POST %s"), *Url);

	const FHttpRequestRef Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(Url);
	Request->SetVerb(TEXT("POST"));
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json; charset=utf-8"));
	Request->SetTimeout(10.f);
	Request->SetContentAsString(Payload);

	Request->OnProcessRequestComplete().BindLambda(
		[OnComplete](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnectedSuccessfully)
		{
			if (!bConnectedSuccessfully || !Response.IsValid())
			{
				UE_LOG(LogTemp, Warning, TEXT("[Auth] 연결 실패"));
				OnComplete(false, nullptr, TEXT("connection_failed"));
				return;
			}

			const FString Content = Response->GetContentAsString();
			UE_LOG(LogTemp, Log, TEXT("[Auth] %d %s"), Response->GetResponseCode(), *Content);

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
		});

	Request->ProcessRequest();
}

void UDataGameInstanceSubsystem::RequestLogin(const FString& InID, const FString& InPW)
{
	if (bRequestInFlight)
	{
		return;
	}
	bRequestInFlight = true;

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("user_id"), InID);
	Body->SetStringField(TEXT("passwd"), InPW);

	SendJsonRequest(TEXT("/login"), Body,
		[this, InID](bool bOk, const TSharedPtr<FJsonObject>& Json, const FString& FailReason)
		{
			bRequestInFlight = false;

			if (!bOk)
			{
				OnLoginResult.Broadcast(false, ReasonToMessage(FailReason));
				return;
			}

			// 브로드캐스트 전에 상태를 먼저 채운다. 구독자가 갱신된 값을 봐야 한다.
			UserID = InID;
			Json->TryGetStringField(TEXT("nickname"), Nickname);
			Json->TryGetNumberField(TEXT("level"), Level);
			bIsLoggedIn = true;

			UE_LOG(LogTemp, Log, TEXT("[Auth] 로그인 성공 %s Lv.%d"), *Nickname, Level);
			OnLoginResult.Broadcast(true, FString::Printf(TEXT("%s님 환영합니다."), *Nickname));
		});
}

void UDataGameInstanceSubsystem::RequestSignup(const FString& InID, const FString& InPW, const FString& InNickname)
{
	if (bRequestInFlight)
	{
		return;
	}
	bRequestInFlight = true;

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("user_id"), InID);
	Body->SetStringField(TEXT("passwd"), InPW);
	Body->SetStringField(TEXT("nickname"), InNickname);

	SendJsonRequest(TEXT("/signup"), Body,
		[this](bool bOk, const TSharedPtr<FJsonObject>& Json, const FString& FailReason)
		{
			bRequestInFlight = false;

			if (!bOk)
			{
				OnSignupResult.Broadcast(false, ReasonToMessage(FailReason));
				return;
			}

			UE_LOG(LogTemp, Log, TEXT("[Auth] 회원가입 성공"));
			OnSignupResult.Broadcast(true, TEXT("회원가입 완료. 로그인하세요."));
		});
}
```

람다가 `this`를 캡처한다. 서브시스템은 GameInstance 수명이라 응답이 도착하는 시점에 항상 살아있다.

- [ ] **Step 4: 컴파일해서 링크까지 성공하는지 확인**

Run:
```bash
"C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" \
  L20260713_Day03Editor Win64 Development \
  -Project="C:\Work\Day06\L20260713_Day03\L20260713_Day03.uproject" -WaitMutex
```
Expected: 마지막 줄에 `Total execution time` 이 나오고 에러 0건. `unresolved external symbol` 이 하나라도 나오면 `Build.cs`의 `HTTP` / `Json` 추가를 다시 확인한다.

- [ ] **Step 5: Commit**

```bash
git add Source/L20260713_Day03/L20260713_Day03.Build.cs Source/L20260713_Day03/DataGameInstanceSubsystem.h Source/L20260713_Day03/DataGameInstanceSubsystem.cpp
git commit -m "feat: 인증 HTTP 요청을 서브시스템에 추가"
```

---

### Task 5: ULoginWidget — C++ 전용 로그인 화면

**Files:**
- Create: `Source/L20260713_Day03/Title/LoginWidget.h`
- Create: `Source/L20260713_Day03/Title/LoginWidget.cpp`

**Interfaces:**
- Consumes: Task 4의 `UDataGameInstanceSubsystem::RequestLogin`, `RequestSignup`, `OnLoginResult`, `OnSignupResult`
- Produces: `ULoginWidget` — Task 6이 `CreateWidget<ULoginWidget>(this, ULoginWidget::StaticClass())`로 생성한다. 생성 시 인자가 필요 없다.

- [ ] **Step 1: `Source/L20260713_Day03/Title/LoginWidget.h` 작성**

```cpp
// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LoginWidget.generated.h"

class UButton;
class UDataGameInstanceSubsystem;
class UEditableTextBox;
class UTextBlock;
class UVerticalBox;

/**
 * 블루프린트 애셋 없이 C++로 위젯 트리를 구성하는 로그인 · 회원가입 화면.
 */
UCLASS()
class L20260713_DAY03_API ULoginWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	virtual void NativeConstruct() override;

	virtual void NativeDestruct() override;

private:
	UPROPERTY()
	TObjectPtr<UEditableTextBox> IDInput;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> PWInput;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> NicknameInput;

	UPROPERTY()
	TObjectPtr<UButton> LoginButton;

	UPROPERTY()
	TObjectPtr<UButton> SignupButton;

	UPROPERTY()
	TObjectPtr<UTextBlock> ResultText;

	UFUNCTION()
	void OnLoginClicked();

	UFUNCTION()
	void OnSignupClicked();

	UFUNCTION()
	void HandleLoginResult(bool bSuccess, const FString& Message);

	UFUNCTION()
	void HandleSignupResult(bool bSuccess, const FString& Message);

	UDataGameInstanceSubsystem* GetAuth() const;

	UButton* MakeLabeledButton(const FName& Name, const FString& Label);

	void AddRow(UVerticalBox* Box, UWidget* Child, float BottomPadding);

	void SetBusy(bool bBusy);

	void ShowMessage(const FString& Message);
};
```

- [ ] **Step 2: `Source/L20260713_Day03/Title/LoginWidget.cpp` 작성**

```cpp
// Fill out your copyright notice in the Description page of Project Settings.


#include "LoginWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"

#include "../DataGameInstanceSubsystem.h"

TSharedRef<SWidget> ULoginWidget::RebuildWidget()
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
			BoxSlot->SetSize(FVector2D(360.f, 320.f));
		}

		UTextBlock* Header = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("HeaderText"));
		Header->SetText(FText::FromString(TEXT("LOGIN")));
		Header->SetJustification(ETextJustify::Center);
		AddRow(Box, Header, 16.f);

		IDInput = WidgetTree->ConstructWidget<UEditableTextBox>(
			UEditableTextBox::StaticClass(), TEXT("IDInput"));
		IDInput->SetHintText(FText::FromString(TEXT("ID")));
		AddRow(Box, IDInput, 8.f);

		PWInput = WidgetTree->ConstructWidget<UEditableTextBox>(
			UEditableTextBox::StaticClass(), TEXT("PWInput"));
		PWInput->SetHintText(FText::FromString(TEXT("Password")));
		PWInput->SetIsPassword(true);
		AddRow(Box, PWInput, 8.f);

		NicknameInput = WidgetTree->ConstructWidget<UEditableTextBox>(
			UEditableTextBox::StaticClass(), TEXT("NicknameInput"));
		NicknameInput->SetHintText(FText::FromString(TEXT("Nickname (회원가입 시에만)")));
		AddRow(Box, NicknameInput, 16.f);

		LoginButton = MakeLabeledButton(TEXT("LoginButton"), TEXT("로그인"));
		AddRow(Box, LoginButton, 8.f);

		SignupButton = MakeLabeledButton(TEXT("SignupButton"), TEXT("회원가입"));
		AddRow(Box, SignupButton, 16.f);

		ResultText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("ResultText"));
		ResultText->SetText(FText::GetEmpty());
		ResultText->SetJustification(ETextJustify::Center);
		AddRow(Box, ResultText, 0.f);
	}

	return Super::RebuildWidget();
}

UButton* ULoginWidget::MakeLabeledButton(const FName& Name, const FString& Label)
{
	UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);

	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), FName(*(Name.ToString() + TEXT("_Label"))));
	Text->SetText(FText::FromString(Label));
	Text->SetJustification(ETextJustify::Center);

	Button->AddChild(Text);
	return Button;
}

void ULoginWidget::AddRow(UVerticalBox* Box, UWidget* Child, float BottomPadding)
{
	if (UVerticalBoxSlot* Slot = Cast<UVerticalBoxSlot>(Box->AddChild(Child)))
	{
		Slot->SetHorizontalAlignment(HAlign_Fill);
		Slot->SetPadding(FMargin(0.f, 0.f, 0.f, BottomPadding));
	}
}

void ULoginWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (LoginButton)
	{
		LoginButton->OnClicked.AddDynamic(this, &ULoginWidget::OnLoginClicked);
	}

	if (SignupButton)
	{
		SignupButton->OnClicked.AddDynamic(this, &ULoginWidget::OnSignupClicked);
	}

	if (UDataGameInstanceSubsystem* Auth = GetAuth())
	{
		Auth->OnLoginResult.AddDynamic(this, &ULoginWidget::HandleLoginResult);
		Auth->OnSignupResult.AddDynamic(this, &ULoginWidget::HandleSignupResult);
	}
}

void ULoginWidget::NativeDestruct()
{
	// 위젯이 사라진 뒤 브로드캐스트가 와도 안전해야 한다.
	if (UDataGameInstanceSubsystem* Auth = GetAuth())
	{
		Auth->OnLoginResult.RemoveDynamic(this, &ULoginWidget::HandleLoginResult);
		Auth->OnSignupResult.RemoveDynamic(this, &ULoginWidget::HandleSignupResult);
	}

	Super::NativeDestruct();
}

UDataGameInstanceSubsystem* ULoginWidget::GetAuth() const
{
	UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetSubsystem<UDataGameInstanceSubsystem>() : nullptr;
}

void ULoginWidget::OnLoginClicked()
{
	const FString ID = IDInput ? IDInput->GetText().ToString() : FString();
	const FString PW = PWInput ? PWInput->GetText().ToString() : FString();

	if (ID.IsEmpty() || PW.IsEmpty())
	{
		ShowMessage(TEXT("ID와 비밀번호를 입력하세요."));
		return;
	}

	UDataGameInstanceSubsystem* Auth = GetAuth();
	if (!Auth)
	{
		ShowMessage(TEXT("서버 오류가 발생했습니다."));
		return;
	}

	SetBusy(true);
	Auth->RequestLogin(ID, PW);
}

void ULoginWidget::OnSignupClicked()
{
	const FString ID = IDInput ? IDInput->GetText().ToString() : FString();
	const FString PW = PWInput ? PWInput->GetText().ToString() : FString();
	const FString Nick = NicknameInput ? NicknameInput->GetText().ToString() : FString();

	if (ID.IsEmpty() || PW.IsEmpty())
	{
		ShowMessage(TEXT("ID와 비밀번호를 입력하세요."));
		return;
	}

	if (Nick.IsEmpty())
	{
		ShowMessage(TEXT("닉네임을 입력하세요."));
		return;
	}

	UDataGameInstanceSubsystem* Auth = GetAuth();
	if (!Auth)
	{
		ShowMessage(TEXT("서버 오류가 발생했습니다."));
		return;
	}

	SetBusy(true);
	Auth->RequestSignup(ID, PW, Nick);
}

void ULoginWidget::HandleLoginResult(bool bSuccess, const FString& Message)
{
	SetBusy(false);
	ShowMessage(Message);
}

void ULoginWidget::HandleSignupResult(bool bSuccess, const FString& Message)
{
	SetBusy(false);
	ShowMessage(Message);
}

void ULoginWidget::SetBusy(bool bBusy)
{
	if (LoginButton)
	{
		LoginButton->SetIsEnabled(!bBusy);
	}

	if (SignupButton)
	{
		SignupButton->SetIsEnabled(!bBusy);
	}

	if (bBusy)
	{
		ShowMessage(TEXT("요청 중..."));
	}
}

void ULoginWidget::ShowMessage(const FString& Message)
{
	if (ResultText)
	{
		ResultText->SetText(FText::FromString(Message));
	}
}
```

- [ ] **Step 3: 컴파일 확인**

Run:
```bash
"C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" \
  L20260713_Day03Editor Win64 Development \
  -Project="C:\Work\Day06\L20260713_Day03\L20260713_Day03.uproject" -WaitMutex
```
Expected: 에러 0건.

- [ ] **Step 4: Commit**

```bash
git add Source/L20260713_Day03/Title/LoginWidget.h Source/L20260713_Day03/Title/LoginWidget.cpp
git commit -m "feat: C++ 전용 로그인 위젯 추가"
```

---

### Task 6: TitlePC 화면 전환과 첫 통합 실행

**Files:**
- Modify: `Source/L20260713_Day03/Title/TitlePC.h`
- Modify: `Source/L20260713_Day03/Title/TitlePC.cpp`

**Interfaces:**
- Consumes: Task 5의 `ULoginWidget`, Task 4의 `OnLoginResult`
- Produces: 로그인 성공 시 `WBP_Title`이 뜨는 완성된 화면 흐름

- [ ] **Step 1: `TitlePC.h` 전체를 교체**

```cpp
// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "TitlePC.generated.h"


class ULoginWidget;
class UTitleWidgetBase;

/**
 * 
 */
UCLASS()
class L20260713_DAY03_API ATitlePC : public APlayerController
{
	GENERATED_BODY()
	
public:
	virtual void BeginPlay() override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI")
	TObjectPtr<UTitleWidgetBase> TitleWidgetInstance;

	UPROPERTY()
	TObjectPtr<ULoginWidget> LoginWidgetInstance;

private:
	UFUNCTION()
	void HandleLoginResult(bool bSuccess, const FString& Message);

	void ShowTitleWidget();
};
```

- [ ] **Step 2: `TitlePC.cpp` 전체를 교체**

```cpp
// Fill out your copyright notice in the Description page of Project Settings.


#include "TitlePC.h"

#include "Engine/GameInstance.h"

#include "LoginWidget.h"
#include "TitleWidgetBase.h"
#include "../DataGameInstanceSubsystem.h"


void ATitlePC::BeginPlay()
{
	Super::BeginPlay();

	// 로그인 위젯은 블루프린트 애셋 없이 C++ 클래스로 바로 만든다.
	LoginWidgetInstance = CreateWidget<ULoginWidget>(this, ULoginWidget::StaticClass());
	if (LoginWidgetInstance)
	{
		LoginWidgetInstance->AddToViewport();
	}

	if (UGameInstance* GI = GetGameInstance())
	{
		if (UDataGameInstanceSubsystem* Auth = GI->GetSubsystem<UDataGameInstanceSubsystem>())
		{
			Auth->OnLoginResult.AddDynamic(this, &ATitlePC::HandleLoginResult);
		}
	}

	bShowMouseCursor = true;
	SetInputMode(FInputModeUIOnly());

	UE_LOG(LogTemp, Warning, TEXT("Title %d"), GetNetMode());
}

void ATitlePC::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 서브시스템은 GameInstance 수명이라 이 컨트롤러보다 오래 산다.
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UDataGameInstanceSubsystem* Auth = GI->GetSubsystem<UDataGameInstanceSubsystem>())
		{
			Auth->OnLoginResult.RemoveDynamic(this, &ATitlePC::HandleLoginResult);
		}
	}

	Super::EndPlay(EndPlayReason);
}

void ATitlePC::HandleLoginResult(bool bSuccess, const FString& Message)
{
	if (!bSuccess)
	{
		return;
	}

	// RemoveFromParent가 위젯의 NativeDestruct를 부르고, 거기서 지금 브로드캐스트 중인
	// OnLoginResult에 RemoveDynamic을 호출한다. 언리얼의 멀티캐스트 델리게이트는 호출
	// 목록의 사본을 순회하므로 브로드캐스트 도중 제거해도 안전하다.
	if (LoginWidgetInstance)
	{
		LoginWidgetInstance->RemoveFromParent();
		LoginWidgetInstance = nullptr;
	}

	ShowTitleWidget();
}

void ATitlePC::ShowTitleWidget()
{
	//path
	FSoftClassPath TitleWidgetClass(TEXT("/Script/UMGEditor.WidgetBlueprint'/Game/Blueprints/Title/UI/WBP_Title.WBP_Title_C'"));

	//#include
	UClass* WidgetClass = TitleWidgetClass.TryLoadClass<UTitleWidgetBase>();
	if (WidgetClass)
	{
		//new
		TitleWidgetInstance = CreateWidget<UTitleWidgetBase>(this, WidgetClass);
		if (TitleWidgetInstance)
		{
			TitleWidgetInstance->AddToViewport();
		}
	}
}
```

- [ ] **Step 3: 컴파일 확인**

Run:
```bash
"C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" \
  L20260713_Day03Editor Win64 Development \
  -Project="C:\Work\Day06\L20260713_Day03\L20260713_Day03.uproject" -WaitMutex
```
Expected: 에러 0건.

- [ ] **Step 4: 회원가입 흐름을 실제로 실행**

준비: 터미널에서 `python Server/app.py`가 떠 있어야 한다.

1. 언리얼 에디터를 열고 Title 레벨에서 PIE 실행.
2. 로그인 화면이 화면 중앙에 뜨는지 확인 — ID / Password / Nickname 입력창 3개, 로그인 / 회원가입 버튼 2개.
3. ID `ue_test`, Password `pw1234`, Nickname `언리얼` 입력 후 **회원가입** 클릭.

Expected:
- 화면에 `회원가입 완료. 로그인하세요.` 표시
- Output Log에 `[Auth] POST http://127.0.0.1:5000/signup`, `[Auth] 200 {"result": "ok"}`, `[Auth] 회원가입 성공`
- Flask 터미널에 `POST /signup HTTP/1.1" 200`

- [ ] **Step 5: 로그인 흐름과 화면 전환을 실행**

같은 PIE 세션에서 ID `ue_test`, Password `pw1234`로 **로그인** 클릭.

Expected:
- Output Log에 `[Auth] 로그인 성공 언리얼 Lv.1`
- 로그인 화면이 사라지고 기존 Title 화면(`WBP_Title`)이 뜬다
- 닉네임 한글이 로그에서 깨지지 않는다

- [ ] **Step 6: DB에 한글이 제대로 들어갔는지 확인**

```bash
python -c "import pymysql; c=pymysql.connect(host='localhost',port=3306,user='root',password='1234567890',database='logindata',charset='utf8mb4'); cur=c.cursor(); cur.execute(\"SELECT user_id, nickname, level FROM users WHERE user_id='ue_test'\"); print(cur.fetchone())"
```

Expected: `('ue_test', '언리얼', 1)`

- [ ] **Step 7: Commit**

```bash
git add Source/L20260713_Day03/Title/TitlePC.h Source/L20260713_Day03/Title/TitlePC.cpp
git commit -m "feat: 로그인 성공 시 Title 화면으로 전환"
```

---

### Task 7: 실패 경로 검증

**Files:** 없음 (코드 변경 없이 스펙 8장의 에러 처리를 확인한다)

**Interfaces:**
- Consumes: Task 1–6의 전체 구현
- Produces: 없음. 이 태스크의 산출물은 확인된 동작이다.

여기서 실패가 나오면 코드를 고치고 해당 태스크로 돌아간다.

- [ ] **Step 1: 입력값 누락 — 요청이 나가지 않아야 한다**

PIE 실행 후 아무것도 입력하지 않고 **로그인** 클릭.

Expected: `ID와 비밀번호를 입력하세요.` 표시. Output Log에 `[Auth] POST` 줄이 **없어야** 한다. Flask 터미널에도 아무 요청이 찍히지 않는다.

- [ ] **Step 2: 닉네임 누락 — 회원가입만 막혀야 한다**

ID와 Password만 채우고 **회원가입** 클릭.

Expected: `닉네임을 입력하세요.` 표시. 요청 나가지 않음.

- [ ] **Step 3: 중복 ID**

ID `ue_test`, Password 아무거나, Nickname 아무거나 넣고 **회원가입** 클릭.

Expected: `이미 사용 중인 ID입니다.` 표시. Output Log에 `[Auth] 409`.

- [ ] **Step 4: 틀린 비밀번호**

ID `ue_test`, Password `wrongpw`로 **로그인** 클릭.

Expected: `ID 또는 비밀번호가 올바르지 않습니다.` 표시. 화면 전환이 일어나지 않는다. Output Log에 `[Auth] 401`.

- [ ] **Step 5: 서버 미기동 — 크래시가 없어야 한다**

Flask 터미널에서 `Ctrl+C`로 서버를 끈 뒤 PIE에서 정상 ID/PW로 **로그인** 클릭.

Expected: `서버에 연결할 수 없습니다.` 표시. Output Log에 `[Auth] 연결 실패`. 에디터가 죽지 않고, 버튼이 다시 활성화되어 재시도할 수 있다.

- [ ] **Step 6: 레벨 왕복 후 바인딩 누적이 없는지 확인**

서버를 다시 켜고, 로그인 → Title 화면 → `StartServer`로 Lobby 진입 → 에디터에서 PIE 중지 → 다시 PIE 실행 → 로그인.

Expected: 로그인 성공 시 `[Auth] 로그인 성공` 로그가 **한 번만** 찍힌다. 두 번 이상 찍히면 `ATitlePC::EndPlay`의 `RemoveDynamic`이 동작하지 않는 것이다.

- [ ] **Step 7: 요청 중 버튼 잠금**

서버를 다시 켜고, 정상 ID/PW를 넣은 뒤 **로그인**을 클릭하고 응답이 오기 전 화면을 본다.

Expected: 클릭 직후 잠깐 `요청 중...`이 뜨고 두 버튼이 회색으로 비활성화된다. 응답이 오면
버튼이 돌아온다. 로컬 서버라 순식간에 지나가므로, 놓쳤다면 Flask 터미널에서 `Ctrl+Z`로 잠시
멈춘 뒤(또는 서버를 끈 뒤) 다시 클릭해 10초 타임아웃 동안 버튼이 잠겨 있는지 확인한다.

- [ ] **Step 8: 서버 테스트 재실행으로 회귀 확인**

Run: `python Server/test_api.py`
Expected: 4개 케이스 전부 PASS, 종료 코드 0.

- [ ] **Step 9: 최종 커밋**

```bash
git add -A
git commit -m "test: 로그인/회원가입 실패 경로 검증 완료"
```

---

## 완료 기준

- `python Server/test_api.py`가 4개 케이스 모두 PASS로 종료 코드 0
- PIE에서 회원가입 → 로그인 → Title 화면 전환이 동작
- `UTitleWidgetBase.h` / `.cpp`에 변경 없음 — `git diff --stat main -- Source/L20260713_Day03/Title/TitleWidgetBase.*` 가 빈 출력
- 블루프린트 애셋을 새로 만들지 않음 — `git status`에 `.uasset` 신규 파일이 없음

### 스펙 8장 에러 처리 표의 커버리지

여덟 항목 중 Task 7이 실제로 확인하는 것은 다섯 개다. 나머지 셋은 인위적으로 재현해야 해서
계획에 넣지 않았다.

| 항목 | 확인 |
|---|---|
| 서버 미기동 / 네트워크 단절 | Task 7 Step 5 |
| 레벨 이동 후 죽은 바인딩 잔존 | Task 7 Step 6 |
| 요청 중 버튼 재클릭 | Task 7 Step 7 |
| 입력값 누락 | Task 7 Step 1·2 |
| 서버 응답 지연 (10초 타임아웃) | Task 7 Step 7의 서버 정지 변형으로 부분 확인 |
| 응답이 JSON 아님 | 미확인 — 서버가 잘못된 본문을 내도록 고쳐야 재현된다 |
| MySQL 미기동 | 미확인 — MySQL 서비스를 내려야 재현된다 |
| 위젯 제거 후 응답 도착 | 미확인 — 응답 도착 직전에 레벨을 바꿔야 재현된다 |

미확인 셋은 코드 경로가 존재하고(각각 `server_error` 파싱 실패 분기, 서버의 `try/except`,
`NativeDestruct`의 `RemoveDynamic`) Task 4·5에서 구현되지만, 런타임 재현 비용이 확인 가치를
넘어선다고 판단했다. 나중에 문제가 생기면 그때 재현 조건을 만들면 된다.
