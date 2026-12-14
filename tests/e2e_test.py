#!/usr/bin/env python3
"""Synthetic zero-PII end-to-end test for wx-fast-extract (Windows & macOS)."""
import hashlib
import json
import os
import sqlite3
import subprocess
import sys
import tempfile
from pathlib import Path

try:
    import zstandard as zstd
    def zcompress(data: bytes) -> bytes:
        return zstd.ZstdCompressor().compress(data)
except ImportError:
    from compression import zstd as pyzstd  # Python 3.14 stdlib
    def zcompress(data: bytes) -> bytes:
        return pyzstd.compress(data)


def build_synthetic_backup(root: Path) -> None:
    snap = root / "2026-01-15"
    (snap / "contact").mkdir(parents=True)
    (snap / "message").mkdir(parents=True)

    # 1. contact.db
    c_con = sqlite3.connect(snap / "contact" / "contact.db")
    c_con.execute("CREATE TABLE contact (username TEXT, remark TEXT, nick_name TEXT)")
    c_con.executemany(
        "INSERT INTO contact VALUES (?, ?, ?)",
        [
            ("wxid_self_demo", "", "Me"),
            ("wxid_alice_demo", "Alice 13812345678", "AliceNick"),
            ("12345@chatroom", "", "DemoGroup"),
            ("gh_official_demo", "", "OfficialAccount"),
        ],
    )
    c_con.commit()
    c_con.close()

    # 2. message_0.db
    m_con = sqlite3.connect(snap / "message" / "message_0.db")
    m_con.execute("CREATE TABLE Name2Id (user_name TEXT)")
    m_con.executemany(
        "INSERT INTO Name2Id (user_name) VALUES (?)",
        [("wxid_self_demo",), ("wxid_alice_demo",), ("12345@chatroom",), ("gh_official_demo",)],
    )

    def mk_msg_table(uid: str):
        t = "Msg_" + hashlib.md5(uid.encode()).hexdigest()
        m_con.execute(
            f"CREATE TABLE [{t}] ("
            "local_id INTEGER PRIMARY KEY AUTOINCREMENT, "
            "server_id INTEGER, local_type INTEGER, real_sender_id INTEGER, "
            "create_time INTEGER, message_content BLOB, WCDB_CT_message_content INTEGER)"
        )
        return t

    t_alice = mk_msg_table("wxid_alice_demo")
    t_grp = mk_msg_table("12345@chatroom")
    t_gh = mk_msg_table("gh_official_demo")

    tx_in_init = (
        "<msg><appmsg><wcpayinfo><paysubtype>1</paysubtype><feedesc>￥120.50</feedesc>"
        "<transferid>TX1001</transferid></wcpayinfo></appmsg></msg>"
    )
    tx_in_recv = (
        "<msg><appmsg><wcpayinfo><paysubtype>3</paysubtype><feedesc>￥120.50</feedesc>"
        "<transferid>TX1001</transferid></wcpayinfo></appmsg></msg>"
    )
    tx_ref_init = (
        "<msg><appmsg><wcpayinfo><paysubtype>1</paysubtype><feedesc>￥50.00</feedesc>"
        "<transferid>TX1002</transferid></wcpayinfo></appmsg></msg>"
    )
    tx_ref_ret = (
        "<msg><appmsg><wcpayinfo><paysubtype>4</paysubtype><feedesc>￥50.00</feedesc>"
        "<transferid>TX1002</transferid></wcpayinfo></appmsg></msg>"
    )
    call_xml = "<voipmsg><msg>通话时长 02:30</msg></voipmsg>"
    daifu_xml = "<msg><appmsg><title>请你帮我付 88.00 元</title></appmsg></msg>"

    alice_rows = [
        # Plain text with phone & key to verify redaction
        (101, 1, 1, 1768435200, b"Hello phone 13987654321 key sk-abcdefgh123456", 0),
        # Zstd-compressed text
        (102, 1, 2, 1768435260, zcompress("Zstd compressed reply".encode("utf-8")), 4),
        # Duplicate server_id (must be deduplicated)
        (102, 1, 2, 1768435260, zcompress("Zstd compressed reply".encode("utf-8")), 4),
        # Transfer in (Alice -> Self, settled 120.50)
        (103, 8589934592049, 2, 1768435300, zcompress(tx_in_init.encode("utf-8")), 4),
        (104, 8589934592049, 1, 1768435310, zcompress(tx_in_recv.encode("utf-8")), 4),
        # Refunded transfer (50.00)
        (105, 8589934592049, 1, 1768435400, tx_ref_init.encode("utf-8"), 0),
        (106, 8589934592049, 2, 1768435410, tx_ref_ret.encode("utf-8"), 0),
        # Voice call 150s = 2.5 min
        (107, 50, 1, 1768435500, call_xml.encode("utf-8"), 0),
        # Daifu card
        (108, 49, 2, 1768435600, daifu_xml.encode("utf-8"), 0),
    ]
    m_con.executemany(
        f"INSERT INTO [{t_alice}] (server_id,local_type,real_sender_id,create_time,message_content,WCDB_CT_message_content) VALUES (?,?,?,?,?,?)",
        alice_rows,
    )

    grp_rows = [
        (201, 1, 3, 1768436000, zcompress(b"wxid_alice_demo:\nGroup hi from Alice"), 4),
        (202, 1, 3, 1768436060, b"wxid_self_demo:\nGroup reply from Me", 0),
    ]
    m_con.executemany(
        f"INSERT INTO [{t_grp}] (server_id,local_type,real_sender_id,create_time,message_content,WCDB_CT_message_content) VALUES (?,?,?,?,?,?)",
        grp_rows,
    )

    # Official account message (must be skipped)
    m_con.execute(
        f"INSERT INTO [{t_gh}] (server_id,local_type,real_sender_id,create_time,message_content,WCDB_CT_message_content) VALUES (301,1,4,1768437000,'Promo',0)"
    )
    m_con.commit()
    m_con.close()


def main() -> None:
    if len(sys.argv) < 2:
        raise SystemExit("Usage: e2e_test.py <path-to-wx_core-binary>")
    exe = sys.argv[1]
    with tempfile.TemporaryDirectory() as td:
        root = Path(td) / "backup"
        build_synthetic_backup(root)

        # 1. --stats
        p = subprocess.run(
            [exe, "--backup", str(root), "--self", "wxid_self_demo", "--stats"],
            capture_output=True, text=True, encoding="utf-8", check=True,
        )
        data = json.loads(p.stdout.strip())
        print("E2E --stats:", json.dumps(data, ensure_ascii=False))
        assert data["snapshot"] == "2026-01-15"
        assert data["valid_chats"] == 2
        assert data["total_messages"] == 10  # 8 unique Alice + 2 Group
        assert data["self_messages"] == 5    # 101, 104, 105, 107, 202
        assert data["transfers"]["unique_tx"] == 2
        assert data["transfers"]["settled_in_cnt"] == 1
        assert abs(data["transfers"]["settled_in_sum"] - 120.50) < 0.005
        assert data["transfers"]["refunded_cnt"] == 1
        assert abs(data["transfers"]["refunded_sum"] - 50.00) < 0.005
        assert data["transfers"]["daifu_cards"] == 1
        assert data["calls"]["total"] == 1 and data["calls"]["connected"] == 1
        assert abs(data["calls"]["minutes"] - 2.5) < 0.05
        assert data["db_files_verified"] == 2

        # 2. --export (jsonl) + redaction check
        out_j = Path(td) / "alice.jsonl"
        subprocess.run(
            [exe, "--backup", str(root), "--self", "wxid_self_demo", "--export", "Alice", "--fmt", "jsonl", "--out", str(out_j)],
            check=True,
        )
        jlines = [json.loads(l) for l in out_j.read_text(encoding="utf-8").splitlines()]
        assert len(jlines) == 8
        raw_text = out_j.read_text(encoding="utf-8")
        assert "13987654321" not in raw_text and "[REDACTED_PHONE]" in raw_text
        assert "13812345678" not in raw_text
        assert "sk-abcdefgh123456" not in raw_text and "[REDACTED_KEY]" in raw_text
        assert "Zstd compressed reply" in raw_text

        # 3. --export-all (md)
        exp_dir = Path(td) / "all_md"
        subprocess.run(
            [exe, "--backup", str(root), "--self", "wxid_self_demo", "--export-all", str(exp_dir), "--fmt", "md"],
            check=True,
        )
        files = list(exp_dir.glob("*.md"))
        assert len(files) == 2
        for f in files:
            assert "13812345678" not in f.name
            content = f.read_text(encoding="utf-8")
            assert "13987654321" not in content and "sk-abcdefgh123456" not in content

        print("ALL E2E TESTS PASSED!")


if __name__ == "__main__":
    main()
