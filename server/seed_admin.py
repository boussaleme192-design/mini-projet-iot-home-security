"""Initialize the database and create the admin user from environment variables.

Usage: python seed_admin.py
"""
from __future__ import annotations

import os
import sqlite3
import sys
from pathlib import Path

import bcrypt
from dotenv import load_dotenv


SCHEMA = """
CREATE TABLE IF NOT EXISTS users (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    username TEXT UNIQUE NOT NULL,
    password_hash TEXT NOT NULL,
    role TEXT NOT NULL DEFAULT 'admin',
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
);

CREATE TABLE IF NOT EXISTS sensors (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    name TEXT UNIQUE NOT NULL,
    location TEXT,
    last_seen TIMESTAMP,
    status TEXT DEFAULT 'unknown'
);

CREATE TABLE IF NOT EXISTS alerts (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    sensor_name TEXT NOT NULL,
    sensor_location TEXT,
    event_type TEXT NOT NULL,
    raw_value TEXT,
    severity TEXT DEFAULT 'high',
    received_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    source_ip TEXT
);

CREATE INDEX IF NOT EXISTS idx_alerts_received_at ON alerts(received_at DESC);
CREATE INDEX IF NOT EXISTS idx_alerts_sensor ON alerts(sensor_name);
"""


def main() -> int:
    here = Path(__file__).parent
    load_dotenv(here / ".env")

    db_path = here / os.environ.get("DATABASE_PATH", "intrusion.db")
    admin_username = os.environ.get("ADMIN_USERNAME", "admin")
    admin_password = os.environ.get("ADMIN_PASSWORD", "Admin@123")

    conn = sqlite3.connect(db_path)
    try:
        conn.executescript(SCHEMA)

        password_hash = bcrypt.hashpw(admin_password.encode(), bcrypt.gensalt()).decode()

        cur = conn.execute("SELECT id FROM users WHERE username = ?", (admin_username,))
        existing = cur.fetchone()
        if existing:
            conn.execute(
                "UPDATE users SET password_hash = ? WHERE username = ?",
                (password_hash, admin_username),
            )
            print(f"Updated password for existing user '{admin_username}'.")
        else:
            conn.execute(
                "INSERT INTO users (username, password_hash, role) VALUES (?, ?, 'admin')",
                (admin_username, password_hash),
            )
            print(f"Created admin user '{admin_username}'.")

        seed_sensors = [
            ("ESP1", "Salon - rez-de-chaussee"),
            ("ESP2", "Couloir - 1er etage"),
            ("PIR-01", "Entree principale"),
            ("PIR-02", "Garage"),
        ]
        for name, location in seed_sensors:
            conn.execute(
                "INSERT OR IGNORE INTO sensors (name, location, status) VALUES (?, ?, 'offline')",
                (name, location),
            )

        conn.commit()
        print(f"Database ready at {db_path}.")
    finally:
        conn.close()

    return 0


if __name__ == "__main__":
    sys.exit(main())
