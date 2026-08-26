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

    print("-" * 48)
    if failures:
        print("실패 %d건: %s" % (len(failures), ", ".join(failures)))
        sys.exit(1)
    print("전체 통과")


if __name__ == "__main__":
    main()
