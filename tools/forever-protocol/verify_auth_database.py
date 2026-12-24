"""Isolated MySQL 8.x verification. Never connect to the user's existing server.
The unique test data dir and shared-memory name are created below the ignored repository build area.
"""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import argparse
import hashlib
import os
import secrets
import signal
import socket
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


def verify_server(db, server, client, cert, key, account, game):
    database = "af_modern_test"
    assert db.shared_name.startswith("AFModernTest_")
    password = secrets.token_hex(24)
    # Dedicated, least privilege synthetic account on the temporary MySQL instance.
    db.run(f"CREATE USER 'af_bnet_fixture'@'localhost' IDENTIFIED BY '{password}';")
    for table in ("account", "account_banned", "forever_bnet_account", "forever_bnet_game_account",
                  "forever_bnet_login_ticket", "forever_bnet_realm"):
        db.run(f"GRANT SELECT ON `{database}`.`{table}` TO 'af_bnet_fixture'@'localhost';")
    db.run(f"GRANT INSERT, UPDATE, DELETE ON `{database}`.forever_bnet_login_ticket TO 'af_bnet_fixture'@'localhost';")
    env = db.env.copy()
    env.pop("MYSQL_PWD", None)
    env["FOREVER_BNET_DB_PASSWORD"] = password
    env["PATH"] = os.pathsep.join((str(db.basedir / "lib"), str(db.basedir / "bin"), env.get("PATH", "")))

    def reserve():
        sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        sock.bind(("127.0.0.1", 0))
        return sock

    def listening(port):
        try:
            with socket.create_connection(("127.0.0.1", port), timeout=0.2):
                return True
        except OSError:
            return False

    def make_args():
        with reserve() as bnet_socket, reserve() as https_socket:
            bnet = bnet_socket.getsockname()[1]
            https = https_socket.getsockname()[1]
        assert bnet != https
        args = [str(server), "--bnet-port", str(bnet), "--https-port", str(https),
                "--https-origin", f"https://localhost:{https}", "--cert", str(cert), "--key", str(key),
                "--db-user", "af_bnet_fixture", "--db-name", database, "--db-shared-memory", db.shared_name]
        return args, bnet, https

    args, bnet, https = make_args()

    # Wrong credential must fail before opening either listener.
    wrong = env.copy()
    wrong["FOREVER_BNET_DB_PASSWORD"] = "invalid-fixture-credential"
    result = subprocess.run(args, env=wrong, capture_output=True, timeout=15, creationflags=db.flags)
    assert result.returncode != 0 and not listening(bnet) and not listening(https), "invalid DB credentials accepted"

    # Valid credential with a missing schema must still fail before listeners open.
    db.run("CREATE DATABASE af_missing_schema;")
    db.run("GRANT SELECT ON af_missing_schema.* TO 'af_bnet_fixture'@'localhost';")
    missing_schema = args.copy()
    missing_schema[missing_schema.index("--db-name") + 1] = "af_missing_schema"
    result = subprocess.run(missing_schema, env=env, capture_output=True, timeout=15, creationflags=db.flags)
    assert result.returncode != 0 and not listening(bnet) and not listening(https), "missing schema accepted"

    # Cert is localhost-only; IP origin must fail even with valid DB options.
    wrong_identity = args.copy()
    wrong_identity[wrong_identity.index("--https-origin") + 1] = f"https://127.0.0.1:{https}"
    result = subprocess.run(wrong_identity, env=env, capture_output=True, timeout=15, creationflags=db.flags)
    assert result.returncode != 0 and not listening(bnet) and not listening(https), "certificate name mismatch accepted"

    # The second bind failure must release the first listener before the process exits.
    with reserve() as occupied:
        occupied.listen()
        occupied_https = occupied.getsockname()[1]
        conflict = args.copy()
        conflict[conflict.index("--https-port") + 1] = str(occupied_https)
        conflict[conflict.index("--https-origin") + 1] = f"https://localhost:{occupied_https}"
        result = subprocess.run(conflict, env=env, capture_output=True, timeout=15, creationflags=db.flags)
        assert result.returncode != 0 and not listening(bnet), "partial standalone startup on port conflict"

    def run_process(args, bnet, https, mode):
        log_path = db.root / f"bnetserver-{mode}.log"
        process = None
        try:
            # A private process group enables a targeted CTRL_BREAK rather than terminating other processes.
            with log_path.open("wb") as log:
                process = subprocess.Popen(args, env=env, stdout=log, stderr=subprocess.STDOUT,
                                           creationflags=getattr(subprocess, "CREATE_NEW_PROCESS_GROUP", 0))
                deadline = time.monotonic() + 20
                while time.monotonic() < deadline:
                    if process.poll() is not None:
                        raise RuntimeError(f"Standalone bnetserver failed startup; see {log_path}")
                    if listening(bnet) and listening(https):
                        break
                    time.sleep(0.1)
                else:
                    raise RuntimeError("Standalone bnetserver dual listeners not ready")

                count_sql = ("SELECT COUNT(*) FROM forever_bnet_login_ticket "
                             f"WHERE bnet_account_id={account} AND consumed_at IS NOT NULL;")
                before = int(db.run(count_sql, database).stdout.strip())
                result = subprocess.run([str(client), "--external", str(cert), str(bnet), str(https),
                                         str(account), str(game), mode], env=env, capture_output=True, text=True,
                                        encoding="utf-8", timeout=30, creationflags=db.flags)
                if result.returncode != 0:
                    raise RuntimeError(f"Standalone TLS client fixture failed: {result.stderr[:350]}")
                print(result.stdout.strip())
                after = int(db.run(count_sql, database).stdout.strip())
                assert after == before + 1, "standalone persistent ticket not consumed exactly once"

                process.send_signal(signal.CTRL_BREAK_EVENT if os.name == "nt" else signal.SIGTERM)
                assert process.wait(timeout=15) == 0, "standalone bnetserver graceful exit failed"
                assert not listening(bnet) and not listening(https), "listener remained open after exit"
        finally:
            if process and process.poll() is None:
                process.terminate()
                process.wait(timeout=15)
    try:
        assert db.run("SELECT COUNT(*) FROM forever_bnet_realm;", database).stdout.strip() == "0"
        run_process(args, bnet, https, "empty")
        # Explicit synthetic metadata only; a second account-region realm must not leak into the selected realm.
        db.run("INSERT INTO forever_bnet_realm(realm_address,game_region,client_build,name,cfg_timezone,"
               "cfg_category,cfg_rules,cfg_language,content_set,super_district) VALUES "
               "(1174470726,2,71619,'Offline Synthetic Realm',1,1,1,1,137,2),"
               "(1174470727,3,71619,'Other Synthetic Realm',1,1,1,1,136,14);", database)
        assert db.run("SELECT COUNT(*) FROM forever_bnet_realm;", database).stdout.strip() == "2"
        run_process(*make_args(), "offline")
    finally:
        env.pop("FOREVER_BNET_DB_PASSWORD", None)
    print("Standalone bnetserver: dual loopback TLS listeners, isolated least-privilege MySQL, one-shot persistent ticket and graceful release passed.")


def verify(db, adapter_test=None, server_test=None, world_test=None):

    db.run("CREATE DATABASE `af_modern_test` CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci;")
    database = "af_modern_test"
    def run(sql):
        return db.run(sql, database).stdout.strip()
    def reject(sql):
        assert db.run(sql, database, require_success=False).returncode != 0, "invalid SQL fixture accepted"
    base = (db.repo / "data/sql/base/db_auth/account.sql").read_text(encoding="utf-8-sig")
    migration = (db.repo / "data/sql/updates/db_auth/2026_12_24_00.sql").read_text(encoding="utf-8-sig")
    run(base)
    if adapter_test or server_test:
        run((db.repo / "data/sql/base/db_auth/account_banned.sql").read_text(encoding="utf-8-sig"))
    columns = run("SELECT COUNT(*) FROM INFORMATION_SCHEMA.COLUMNS WHERE TABLE_SCHEMA='af_modern_test' AND TABLE_NAME='account';")
    assert run("SELECT COUNT(*) FROM account;") == "0"
    run(migration)
    run(migration)
    realm_migration = (db.repo / "data/sql/updates/db_auth/2026_12_24_01.sql").read_text(encoding="utf-8-sig")
    run(realm_migration)
    run(realm_migration)
    world_migration = (db.repo / "data/sql/updates/db_auth/2026_12_24_02.sql").read_text(encoding="utf-8-sig")
    run(world_migration)
    run(world_migration)
    assert run("SELECT COUNT(*) FROM INFORMATION_SCHEMA.COLUMNS WHERE TABLE_SCHEMA='af_modern_test' AND TABLE_NAME='account';") == columns
    assert run("SELECT COUNT(*) FROM account;") == "0"
    assert run("SELECT COUNT(*) FROM INFORMATION_SCHEMA.TABLES WHERE TABLE_SCHEMA='af_modern_test' AND TABLE_NAME IN ('forever_bnet_account','forever_bnet_game_account','forever_bnet_login_ticket','forever_bnet_realm','forever_world_join_grant');") == "5"
    assert run("SELECT COUNT(*) FROM forever_bnet_realm;") == "0"
    assert run("SELECT COUNT(*) FROM forever_world_join_grant;") == "0"
    realm_insert = ("INSERT INTO forever_bnet_realm(realm_address,game_region,client_build,name,"
                    "cfg_timezone,cfg_category,cfg_rules,cfg_language,content_set,super_district) VALUES ")
    reject(realm_insert + "(1174470726,2,71542,'WrongBuild',1,1,1,1,137,2);")
    reject(realm_insert + "(1174470726,2,71619,'WrongPair',1,1,1,1,136,2);")
    reject(realm_insert + "(1174470726,2,71619,'WrongCategory',1,54,1,1,137,2);")
    reject(realm_insert + "(1174470726,2,71619,'WrongRules',1,1,15,1,137,2);")
    reject(realm_insert + "(0,2,71619,'WrongAddress',1,1,1,1,137,2);")
    run(realm_insert + "(1174470726,2,71619,'ExplicitTest',1,1,1,1,136,14);")
    reject(realm_insert + "(1174470726,3,71619,'Duplicate',1,1,1,1,137,2);")
    run("DELETE FROM forever_bnet_realm;")
    if adapter_test or server_test:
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
        run(realm_insert + "(1174470726,2,71619,'Offline Synthetic Test',1,1,1,1,137,2),"
            "(1174470727,3,71619,'Other Synthetic Test',1,1,1,1,136,14);")
        run("INSERT INTO forever_bnet_account(login,srp_salt,srp_verifier,enabled,created_at) "
            "VALUES ('DISABLED@LOCAL',UNHEX(REPEAT('11',32)),UNHEX(REPEAT('22',256)),0,UTC_TIMESTAMP(6));")
        disabled_account = int(run("SELECT id FROM forever_bnet_account WHERE login='DISABLED@LOCAL';"))
        run("INSERT INTO account(username,salt,verifier) VALUES ('SYNTHETIC_DISABLED_GAME',UNHEX(REPEAT('33',32)),UNHEX(REPEAT('44',32)));")
        disabled_game = int(run("SELECT id FROM account WHERE username='SYNTHETIC_DISABLED_GAME';"))
        run(f"INSERT INTO forever_bnet_game_account(game_account_id,bnet_account_id,display_name,region) VALUES ({disabled_game},{disabled_account},'DisabledSynthetic',2);")
        run("INSERT INTO account(username,salt,verifier,locked) VALUES ('SYNTHETIC_LOCKED_GAME',UNHEX(REPEAT('33',32)),UNHEX(REPEAT('44',32)),1);")
        locked_game = int(run("SELECT id FROM account WHERE username='SYNTHETIC_LOCKED_GAME';"))
        run(f"INSERT INTO forever_bnet_game_account(game_account_id,bnet_account_id,display_name,region) VALUES ({locked_game},{account},'LockedSynthetic',2);")
        world_insert = ("INSERT INTO forever_world_join_grant(digest,bnet_account_id,game_account_id,realm_address,"
                        "game_region,client_build,platform_type,client_arch,client_type,issued_at,expires_at) VALUES ")
        expired_digest = hashlib.sha256(("WG-" + "A"*40).encode()).hexdigest()
        disabled_digest = hashlib.sha256(("WG-" + "B"*40).encode()).hexdigest()
        run(world_insert + f"(UNHEX('{expired_digest}'),{account},{game},1174470726,2,71619,5728622,7878196,5730135,"
            "UTC_TIMESTAMP(6)-INTERVAL 60 SECOND,UTC_TIMESTAMP(6)-INTERVAL 30 SECOND);")
        run(world_insert + f"(UNHEX('{disabled_digest}'),{disabled_account},{disabled_game},1174470726,2,71619,5728622,7878196,5730135,"
            "UTC_TIMESTAMP(6),UTC_TIMESTAMP(6)+INTERVAL 30 SECOND);")
        reject(world_insert + f"(UNHEX(REPEAT('FF',32)),{account},{game},1174470726,2,71619,5728622,7878196,5730135,"
            "UTC_TIMESTAMP(6),UTC_TIMESTAMP(6)+INTERVAL 31 SECOND);")
        env = db.env.copy()
        env.update(AF_AUTH_TEST_MEMORY=db.shared_name, AF_AUTH_TEST_PASSWORD=db.env["MYSQL_PWD"], AF_AUTH_TEST_DATABASE=database)
        env.update(AF_AUTH_TEST_BANNED_GAME=str(banned), AF_AUTH_TEST_DISABLED_ACCOUNT=str(disabled_account),
                   AF_AUTH_TEST_DISABLED_GAME=str(disabled_game), AF_AUTH_TEST_LOCKED_GAME=str(locked_game))
        env["PATH"] = os.pathsep.join((str(db.basedir / "lib"), str(db.basedir / "bin"), env.get("PATH", "")))
        from test_roster_fixture import prepare_roster
        prepare_roster(db, env, account, game)
        result = subprocess.run([str(adapter_test)], env=env, text=True, encoding="utf-8", capture_output=True,
                                timeout=60, creationflags=db.flags)
        if result.returncode != 0:
            raise RuntimeError(f"Modern repository fixture failed: {result.stderr[:350]}")
        print(result.stdout.strip())
        assert int(run("SELECT COUNT(*) FROM forever_world_join_grant WHERE consumed_at IS NOT NULL;")) == 1
        if world_test:
            result = subprocess.run([str(world_test), "--database"], env=env, text=True, encoding="utf-8",
                                    capture_output=True, timeout=60, creationflags=db.flags)
            if result.returncode:
                raise RuntimeError(f"World durable TCP fixture failed: {result.stderr[:350]}")
            print(result.stdout.strip())
            assert int(run("SELECT COUNT(*) FROM forever_world_join_grant WHERE consumed_at IS NOT NULL;")) == 2
        assert run("SELECT COUNT(*) FROM forever_world_join_grant WHERE OCTET_LENGTH(digest)<>32;") == "0"
        run("DELETE FROM forever_bnet_realm;")
        assert run("SELECT COUNT(*) FROM forever_world_join_grant;") == "0"
        run(f"DELETE FROM forever_bnet_account WHERE id={disabled_account};")
        run(f"DELETE FROM account WHERE id IN ({disabled_game},{locked_game});")
    if server_test:
        verify_server(db, *server_test, account, game)
    run(f"DELETE FROM forever_bnet_account WHERE id={account};")
    assert run("SELECT COUNT(*) FROM forever_bnet_game_account;") == "0" and run("SELECT COUNT(*) FROM forever_bnet_login_ticket;") == "0"
    assert run("SELECT COUNT(*) FROM account;") == ("2" if adapter_test else "1")
    print("Isolated MySQL: migration/reapply, legacy schema unchanged, constraints, explicit mapping, expiry/revocation/disabled, concurrent consume [0,1], foreign-key cleanup passed.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mysql-basedir", default=r"C:\mysql")
    parser.add_argument("--adapter-test", type=Path, help="run verified native repository fixture on this isolated server")
    parser.add_argument("--server-test", nargs=4, type=Path, metavar=("SERVER", "CLIENT", "CERT", "KEY"),
                        help="run standalone bnetserver against the isolated DB and explicit test TLS fixture")
    parser.add_argument("--world-test", type=Path, help="run synthetic TCP durable grant fixture on isolated server")
    options = parser.parse_args()
    repo = Path(__file__).resolve().parents[2]
    adapter_test = options.adapter_test.resolve() if options.adapter_test else None
    if adapter_test and (not adapter_test.is_relative_to(repo / "build-forever-protocol") or not adapter_test.is_file()):
        raise RuntimeError("Adapter test executable must be inside the ignored protocol build directory")
    server_test = tuple(path.resolve() for path in options.server_test) if options.server_test else None
    if server_test and (not all(path.is_file() for path in server_test) or
                        not all(path.is_relative_to(repo / "build-forever-protocol") for path in server_test)):
        raise RuntimeError("Standalone fixture requires verified build executables and explicit TLS test paths")
    world_test = options.world_test.resolve() if options.world_test else None
    if world_test and (not adapter_test or not world_test.is_relative_to(repo / "build-forever-protocol") or not world_test.is_file()):
        raise RuntimeError("World TCP fixture requires isolated adapter and verified build executable")
    db = IsolatedMySQL(repo, Path(options.mysql_basedir))
    try:
        db.start()
        verify(db, adapter_test, server_test, world_test)
    finally:
        db.close()
        print("Isolated shared-memory test server stopped.")


if __name__ == "__main__":
    main()
