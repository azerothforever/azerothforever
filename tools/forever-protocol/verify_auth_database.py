"""Isolated MySQL 8.x verification. Never connect to the user's existing server.
The unique test data dir and shared-memory name are created below the ignored repository build area.
"""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import argparse
import os
import secrets
import subprocess
import time


class IsolatedMySQL:
    def __init__(self, repo, basedir):
        self.repo = repo.resolve()
        self.basedir = basedir.resolve()
        self.mysql = self.basedir / "bin/mysql.exe"
        self.mysqld = self.basedir / "bin/mysqld.exe"
        self.mysqladmin = self.basedir / "bin/mysqladmin.exe"
        for path in (self.mysql, self.mysqld, self.mysqladmin):
            if not path.is_file():
                raise RuntimeError(f"Missing MySQL test executable: {path.name}")
        self.root = self.repo / "build-forever-auth-dbtest" / secrets.token_hex(8)
        self.root.mkdir(parents=True, exist_ok=False)
        self.data = self.root / "data"
        self.data.mkdir()
        assert self.data.resolve().is_relative_to(self.repo / "build-forever-auth-dbtest")
        self.shared_name = "AFModernTest_" + self.root.name
        self.process = None
        self.env = dict(os.environ)
        self.env.pop("MYSQL_PWD", None)
        self.options = ["--no-defaults", "--protocol=MEMORY", "--host=localhost", f"--shared-memory-base-name={self.shared_name}", "--user=root", "--connect-timeout=2"]
        self.flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
        self.ready = False

    def start(self):
        common = [str(self.mysqld), "--no-defaults", f"--basedir={self.basedir}", f"--datadir={self.data}",
                  "--skip-networking", "--secure-file-priv=NULL", "--innodb_buffer_pool_size=64M",
                  "--performance_schema=OFF"]
        init = subprocess.run(common + ["--initialize-insecure", f"--log-error={self.root / 'initialize.log'}"],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=240, creationflags=self.flags)
        if init.returncode != 0:
            raise RuntimeError(f"Isolated MySQL initialization failed ({init.returncode}); see {self.root / 'initialize.log'}")
        self.process = subprocess.Popen(common + ["--shared-memory=ON", f"--shared-memory-base-name={self.shared_name}", "--require_secure_transport=ON", "--mysqlx=OFF",
            "--skip-log-bin", f"--log-error={self.root / 'server.log'}", f"--pid-file={self.root / 'server.pid'}"],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, creationflags=self.flags)
        for attempt in range(90):
            if self.process.poll() is not None:
                raise RuntimeError(f"Isolated MySQL failed to start; see {self.root / 'server.log'}")
            try:
                result = self.run("SELECT 1;", require_success=False)
                if result.returncode == 0 and result.stdout.strip() == "1":
                    break
            except subprocess.TimeoutExpired:
                pass
            time.sleep(1)
        else:
            raise RuntimeError("Isolated shared-memory server did not become ready")
        self.ready = True
        # Empty root exists only in the isolated secure shared-memory test server during initialization.
        password = secrets.token_hex(24)
        self.run(f"ALTER USER 'root'@'localhost' IDENTIFIED BY '{password}';")
        self.env["MYSQL_PWD"] = password

    def run(self, sql, database=None, require_success=True):
        args = [str(self.mysql), *self.options, "--batch", "--skip-column-names", "--raw"]
        if database:
            args.append(f"--database={database}")
        result = subprocess.run(args, input=sql, text=True, encoding="utf-8", capture_output=True,
                                env=self.env, timeout=60, creationflags=self.flags)
        if require_success and result.returncode:
            # All test SQL, except the initial root setup, contains synthetic values only.
            raise RuntimeError(f"Isolated MySQL statement failed ({result.returncode}): {result.stderr[:350] if 'ALTER USER' not in sql else 'root setup'}")
        return result

    def close(self):
        if self.process and self.process.poll() is None:
            if self.ready:
                try:
                    subprocess.run([str(self.mysqladmin), *self.options, "shutdown"],
                        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=self.env, timeout=30, creationflags=self.flags)
                except subprocess.TimeoutExpired:
                    pass
            try:
                self.process.wait(timeout=30)
            except subprocess.TimeoutExpired:
                # This process owns only the unique test data dir, never the user's server.
                self.process.terminate()
                self.process.wait(timeout=30)
        self.env.pop("MYSQL_PWD", None)


def verify(db, adapter_test=None):
    db.run("CREATE DATABASE `af_modern_test` CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci;")
    database = "af_modern_test"
    def run(sql):
        return db.run(sql, database).stdout.strip()
    def reject(sql):
        assert db.run(sql, database, require_success=False).returncode != 0, "invalid SQL fixture accepted"
    base = (db.repo / "data/sql/base/db_auth/account.sql").read_text(encoding="utf-8-sig")
    migration = (db.repo / "data/sql/updates/db_auth/2026_12_24_00.sql").read_text(encoding="utf-8-sig")
    run(base)
    if adapter_test:
        run((db.repo / "data/sql/base/db_auth/account_banned.sql").read_text(encoding="utf-8-sig"))
    columns = run("SELECT COUNT(*) FROM INFORMATION_SCHEMA.COLUMNS WHERE TABLE_SCHEMA='af_modern_test' AND TABLE_NAME='account';")
    assert run("SELECT COUNT(*) FROM account;") == "0"
    run(migration)
    run(migration)
    assert run("SELECT COUNT(*) FROM INFORMATION_SCHEMA.COLUMNS WHERE TABLE_SCHEMA='af_modern_test' AND TABLE_NAME='account';") == columns
    assert run("SELECT COUNT(*) FROM account;") == "0"
    assert run("SELECT COUNT(*) FROM INFORMATION_SCHEMA.TABLES WHERE TABLE_SCHEMA='af_modern_test' AND TABLE_NAME IN ('forever_bnet_account','forever_bnet_game_account','forever_bnet_login_ticket');") == "3"
    if adapter_test:
        from verify_srp2_vectors import generate
        fixture = generate()[0]
        values = f"UNHEX('{fixture[2]}'),UNHEX('{fixture[5]}'),UTC_TIMESTAMP(6)"
    else:
        values = "UNHEX(REPEAT('11',32)),UNHEX(REPEAT('22',256)),UTC_TIMESTAMP(6)"
    run("INSERT INTO forever_bnet_account(login,srp_salt,srp_verifier,created_at) VALUES ('SYNTHETIC@LOCAL'," + values + ");")
    reject("INSERT INTO forever_bnet_account(login,srp_salt,srp_verifier,created_at) VALUES ('synthetic@local'," + values + ");")
    reject("INSERT INTO forever_bnet_account(login,srp_version,srp_salt,srp_verifier,created_at) VALUES ('BAD@LOCAL',1," + values + ");")
    reject("INSERT INTO forever_bnet_account(login,srp_salt,srp_verifier,created_at) VALUES ('SYNTHETIC@LOCAL'," + values + ");")
    reject("INSERT INTO forever_bnet_account(login,srp_salt,srp_verifier,created_at) VALUES ('SHORT@LOCAL',UNHEX(REPEAT('11',32)),UNHEX(REPEAT('22',255)),UTC_TIMESTAMP(6));")
    account = int(run("SELECT id FROM forever_bnet_account WHERE login='SYNTHETIC@LOCAL';"))
    run("INSERT INTO account(username,salt,verifier) VALUES ('SYNTHETIC_GAME',UNHEX(REPEAT('33',32)),UNHEX(REPEAT('44',32)));")
    game = int(run("SELECT id FROM account WHERE username='SYNTHETIC_GAME';"))
    reject(f"INSERT INTO forever_bnet_game_account(game_account_id,bnet_account_id,display_name,region) VALUES ({game},{account},'SyntheticWoW',0);")
    reject(f"INSERT INTO forever_bnet_game_account(game_account_id,bnet_account_id,display_name,region) VALUES (4294967295,{account},'SyntheticWoW',2);")
    run(f"INSERT INTO forever_bnet_game_account(game_account_id,bnet_account_id,display_name,region) VALUES ({game},{account},'SyntheticWoW',2);")
    reject(f"INSERT INTO forever_bnet_game_account(game_account_id,bnet_account_id,display_name,region) VALUES ({game},{account},'Duplicate',2);")
    def insert_ticket(digest, issued="UTC_TIMESTAMP(6)", expires="UTC_TIMESTAMP(6) + INTERVAL 5 MINUTE", revoked="NULL"):
        run(f"INSERT INTO forever_bnet_login_ticket(digest,bnet_account_id,issued_at,expires_at,revoked_at) VALUES (UNHEX('{digest}'),{account},{issued},{expires},{revoked});")
    def consume(digest):
        return int(run(f"START TRANSACTION; UPDATE forever_bnet_login_ticket t JOIN forever_bnet_account a ON a.id=t.bnet_account_id SET t.consumed_at=UTC_TIMESTAMP(6) WHERE t.digest=UNHEX('{digest}') AND t.consumed_at IS NULL AND t.revoked_at IS NULL AND t.expires_at>UTC_TIMESTAMP(6) AND a.enabled=1; SELECT ROW_COUNT(); COMMIT;"))
    live = "AA" * 32
    insert_ticket(live)
    assert run(f"SELECT bnet_account_id FROM forever_bnet_login_ticket WHERE digest=UNHEX('{live}') AND consumed_at IS NULL AND revoked_at IS NULL AND expires_at>UTC_TIMESTAMP(6);") == str(account)
    with ThreadPoolExecutor(max_workers=2) as pool:
        counts = list(pool.map(consume, (live, live)))
    assert sorted(counts) == [0, 1] and consume(live) == 0, "concurrent ticket consumption mismatch"
    expired = "BB" * 32
    insert_ticket(expired, "UTC_TIMESTAMP(6) - INTERVAL 2 MINUTE", "UTC_TIMESTAMP(6) - INTERVAL 1 MINUTE")
    assert consume(expired) == 0
    revoked = "CC" * 32
    insert_ticket(revoked, "UTC_TIMESTAMP(6) - INTERVAL 1 MINUTE", "UTC_TIMESTAMP(6) + INTERVAL 1 MINUTE", "UTC_TIMESTAMP(6)")
    assert consume(revoked) == 0
    disabled = "DD" * 32
    insert_ticket(disabled)
    run(f"UPDATE forever_bnet_account SET enabled=0 WHERE id={account};")
    assert consume(disabled) == 0
    run(f"UPDATE forever_bnet_account SET enabled=1 WHERE id={account};")
    assert consume(disabled) == 1
    reject(f"INSERT INTO forever_bnet_login_ticket(digest,bnet_account_id,issued_at,expires_at) VALUES (UNHEX(REPEAT('EE',32)),{account},UTC_TIMESTAMP(6),UTC_TIMESTAMP(6)+INTERVAL 2 HOUR);")
    if adapter_test:
        run("INSERT INTO account(username,salt,verifier) VALUES ('SYNTHETIC_BANNED_GAME',UNHEX(REPEAT('55',32)),UNHEX(REPEAT('66',32)));")
        banned = int(run("SELECT id FROM account WHERE username='SYNTHETIC_BANNED_GAME';"))
        run(f"INSERT INTO forever_bnet_game_account(game_account_id,bnet_account_id,display_name,region) VALUES ({banned},{account},'SyntheticBanned',2);")
        run(f"INSERT INTO account_banned(id,bandate,unbandate,bannedby,banreason,active) VALUES ({banned},UNIX_TIMESTAMP(),UNIX_TIMESTAMP(),'test','synthetic',1);")
        env = db.env.copy()
        env.update(AF_AUTH_TEST_MEMORY=db.shared_name, AF_AUTH_TEST_PASSWORD=db.env["MYSQL_PWD"], AF_AUTH_TEST_DATABASE=database)
        env["PATH"] = os.pathsep.join((str(db.basedir / "lib"), str(db.basedir / "bin"), env.get("PATH", "")))
        result = subprocess.run([str(adapter_test)], env=env, text=True, encoding="utf-8", capture_output=True,
                                timeout=60, creationflags=db.flags)
        if result.returncode != 0:
            raise RuntimeError(f"Modern repository fixture failed: {result.stderr[:350]}")
        print(result.stdout.strip())
    run(f"DELETE FROM forever_bnet_account WHERE id={account};")
    assert run("SELECT COUNT(*) FROM forever_bnet_game_account;") == "0" and run("SELECT COUNT(*) FROM forever_bnet_login_ticket;") == "0"
    assert run("SELECT COUNT(*) FROM account;") == ("2" if adapter_test else "1")
    print("Isolated MySQL: migration/reapply, legacy schema unchanged, constraints, explicit mapping, expiry/revocation/disabled, concurrent consume [0,1], foreign-key cleanup passed.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mysql-basedir", default=r"C:\mysql")
    parser.add_argument("--adapter-test", type=Path, help="run verified native repository fixture on this isolated server")
    options = parser.parse_args()
    repo = Path(__file__).resolve().parents[2]
    adapter_test = options.adapter_test.resolve() if options.adapter_test else None
    if adapter_test and (not adapter_test.is_relative_to(repo / "build-forever-protocol") or not adapter_test.is_file()):
        raise RuntimeError("Adapter test executable must be inside the ignored protocol build directory")
    db = IsolatedMySQL(repo, Path(options.mysql_basedir))
    try:
        db.start()
        verify(db, adapter_test)
    finally:
        db.close()
        print("Isolated shared-memory test server stopped.")


if __name__ == "__main__":
    main()
