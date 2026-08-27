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
