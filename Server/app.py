"""로그인 · 회원가입 HTTP API.

이 파일만 MySQL에 접근한다. 언리얼 클라이언트는 HTTP로만 말을 건다.
"""

import hashlib
import secrets

import pymysql
from flask import Flask, jsonify, request

DB_HOST = "localhost"
DB_PORT = 3306
DB_USER = "root"
DB_PASSWORD = "1234567890"
DB_NAME = "logindata"
DB_CHARSET = "utf8mb4"

SERVER_TTL_SECONDS = 30
DEFAULT_GAME_PORT = 7777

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


@app.post("/login")
def login():
    try:
        body = request.get_json(silent=True) or {}
        user_id = (body.get("user_id") or "").strip()
        passwd = body.get("passwd") or ""
        server_ip = (body.get("server_ip") or "").strip()

        if not user_id or not passwd:
            return fail("bad_request", 400)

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
    except Exception:
        app.logger.exception("login failed")
        return fail("server_error", 500)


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

                # 만료 행을 지운 뒤에도 남아 있으면 살아 있는 방이다. 소유자가 누구든 거절한다.
                # 같은 계정이라도 막는 이유: 서버는 "PIE를 껐다 켠 재등록"과
                # "이미 돌고 있는데 또 여는 것"을 구분할 방법이 없다. 둘 다
                # 같은 계정·같은 주소·살아 있는 행으로 똑같이 보인다.
                # 덮어쓰기를 허용하면 먼저 연 쪽의 server_key가 조용히 무효화되고,
                # 목록은 아무도 붙을 수 없는 주소를 가리키게 된다.
                # 정상 종료는 등록 해제를 보내므로 곧바로 다시 열 수 있고,
                # 강제 종료여도 TTL이 지나면 풀린다.
                cur.execute(
                    "SELECT idx FROM game_servers WHERE ip = %s AND port = %s",
                    (ip, port),
                )
                if cur.fetchone() is not None:
                    return fail("address_taken", 409)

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


if __name__ == "__main__":
    app.run(host=SERVER_HOST, port=SERVER_PORT)
