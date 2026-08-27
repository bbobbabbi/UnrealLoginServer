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

OTHER_USER_ID = "test_other_" + SUFFIX
OTHER_NICKNAME = "다른닉"

# RFC 5737 문서화 예약 대역. 실제 장비 주소와 겹치지 않는다.
SERVER_IP = "203.0.113.10"
SERVER_IP2 = "203.0.113.11"
UNKNOWN_IP = "203.0.113.99"
# 직전 실행이 등록한 주소가 TTL(30초) 안에 살아 있으면 다른 계정으로는 등록할 수 없어
# 케이스 5가 실패한다. 실행마다 포트를 달리해 이전 실행과 겹치지 않게 한다.
SERVER_PORT = 20000 + int(SUFFIX) % 10000

server_key = None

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


def get(path):
    return requests.get(BASE + path, timeout=10)


def find_server(servers, ip, port):
    for entry in servers:
        if entry.get("ip") == ip and entry.get("port") == port:
            return entry
    return None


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


def case6_1_register_address_taken():
    # 두 번째 계정을 만들어, 케이스 5가 등록한 주소를 가로채려 시도한다.
    signup = post("/signup", {"user_id": OTHER_USER_ID, "passwd": PASSWD,
                              "nickname": OTHER_NICKNAME})
    if signup.status_code != 200:
        check("6-1. 다른 계정이 남의 주소를 가로채지 못함", False,
              "보조 계정 생성 실패 status=%d body=%s" % (signup.status_code, signup.text))
        return

    r = post("/server/register",
             {"user_id": OTHER_USER_ID, "passwd": PASSWD, "ip": SERVER_IP, "port": SERVER_PORT})
    ok = r.status_code == 409 and r.json().get("reason") == "address_taken"
    check("6-1. 다른 계정이 남의 주소를 가로채지 못함", ok,
          "status=%d body=%s" % (r.status_code, r.text))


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


def main():
    print("대상 서버: " + BASE)
    print("테스트 계정: " + USER_ID)
    print("-" * 48)

    if not case1_signup_new():
        print("-" * 48)
        print("1번이 실패해 나머지 케이스를 건너뛴다.")
        sys.exit(1)

    case2_signup_duplicate()
    case3_login_ok()
    case4_login_wrong_password()

    if not case5_register_server():
        print("-" * 48)
        print("5번이 실패해 서버 관련 케이스를 건너뛴다.")
        sys.exit(1)

    case6_register_wrong_password()
    case6_1_register_address_taken()
    case7_list_contains_server()
    case8_login_with_registered_server()
    case9_login_with_unknown_server()

    case10_heartbeat()
    case11_heartbeat_bad_key()
    case12_reregister_same_address()
    case13_unregister()
    case14_login_after_unregister()
    case15_ttl_expiry()

    print("-" * 48)
    if failures:
        print("실패 %d건: %s" % (len(failures), ", ".join(failures)))
        sys.exit(1)
    print("전체 통과")


if __name__ == "__main__":
    main()
