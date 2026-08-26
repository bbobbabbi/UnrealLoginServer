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


if __name__ == "__main__":
    app.run(host=SERVER_HOST, port=SERVER_PORT)
