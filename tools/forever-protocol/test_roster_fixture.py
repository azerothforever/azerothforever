"""Synthetic roster rows for the explicitly isolated MySQL verification only."""
import secrets


def prepare_roster(db, env, bound_account, bound_game):
    database = "af_modern_characters_test"
    user = "af_roster_readonly"
    password = secrets.token_hex(24)
    db.run(f"CREATE DATABASE {database} CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci;")
    migration = (db.repo / "data/sql/updates/pending_db_characters/rev_1798083223000000000.sql").read_text(
        encoding="utf-8-sig")
    db.run(migration, database)
    db.run(migration, database)
    assert db.run("SELECT COUNT(*) FROM forever_character_roster;", database).stdout.strip() == "0"
    location_migration = (db.repo / "data/sql/updates/pending_db_characters/rev_1798086100000000000.sql").read_text(
        encoding="utf-8-sig")
    db.run(location_migration, database)
    db.run(location_migration, database)
    assert db.run("SELECT COUNT(*) FROM forever_character_location;", database).stdout.strip() == "0"


    def row(bnet, game, realm, region, guid, name, pos):
        raw_guid = guid.to_bytes(8, "little") + bytes(7) + bytes([12])
        raw_name = name.encode("utf-8") if isinstance(name, str) else name
        return (f"({realm},{bnet},{game},{region},UNHEX('{raw_guid.hex()}'),UNHEX('{raw_name.hex()}'),"
                f"1,1,0,1,{pos})")

    realm = 0x46010046
    values = [row(101, 201, realm, 2, 3, "Alpha", 2),
              row(101, 201, realm, 2, 2, "中文", 1),
              row(101, 201, realm, 2, 1, "Beta", 1),
              row(102, 202, realm, 2, 4, "Other", 1),
              row(101, 203, realm, 2, 5, "OtherGame", 1),
              row(103, 201, realm, 2, 6, "OtherBnet", 1),
              row(101, 201, realm + 1, 2, 1, "OtherRealm", 1),
              row(101, 201, realm, 3, 7, "OtherRegion", 1),
              row(300, 400, realm, 2, 8, bytes([0xC0, 0x80]), 1),
              row(301, 401, realm, 2, 9, bytes([0, 65]), 1),
              row(302, 402, realm, 2, 10, bytes([0xED, 0xA0, 0x80]), 1),
              row(303, 403, realm, 2, 11, bytes([0xF4, 0x90, 0x80, 0x80]), 1)]
    values += [row(200, 300, realm, 2, 1000 + i, f"Overflow{i}", i) for i in range(65)]
    values += [row(bound_account, bound_game, realm, 2, 90001, "AuthorizedRoster", 1),
               row(bound_account, bound_game, realm + 1, 2, 90002, "ForeignRealmRoster", 1),
               row(bound_account + 10000, bound_game, realm, 2, 90003, "ForeignAccountRoster", 1)]
    prefix = ("INSERT INTO forever_character_roster(realm_address,bnet_account_id,game_account_id,game_region,"
              "guid,name,race,character_class,sex,level,slot_position) VALUES ")
    db.run(prefix + ",".join(values) + ";", database)
    rejected = db.run(prefix + f"({realm},101,201,2,UNHEX(REPEAT('00',16)),X'41',1,1,0,1,0);",
                      database, require_success=False)
    assert rejected.returncode != 0, "zero GUID constraint failed"
    def location(realm_id, guid, bnet, game, region, map_id=1, build=71619, revision=7, x="1.25"):
        raw_guid = guid.to_bytes(8, "little") + bytes(7) + bytes([12])
        return (f"({realm_id},UNHEX('{raw_guid.hex()}'),{bnet},{game},{region},{build},{map_id},"
                f"{x},-2.5,3.75,0.5,{revision})")

    loc_prefix = ("INSERT INTO forever_character_location(realm_address,guid,bnet_account_id,game_account_id,"
                  "game_region,client_build,map_id,position_x,position_y,position_z,orientation,revision) VALUES ")
    locations = [location(realm, 1, 101, 201, 2),
                 location(realm, 3, 102, 201, 2),  # stale location belongs to a different owner
                 location(realm, 4, 102, 202, 2, map_id=2, revision=9),
                 location(realm + 1, 1, 101, 201, 2, map_id=3, revision=11)]
    db.run(loc_prefix + ",".join(locations) + ";", database)
    for bad in (location(realm, 2, 101, 201, 2, build=71542),
                location(realm, 2, 101, 201, 2, map_id=-1),
                location(realm, 2, 101, 201, 2, revision=0),
                location(realm, 2, 101, 201, 2, x="NULL")):
        assert db.run(loc_prefix + bad + ";", database, require_success=False).returncode != 0
    assert db.run("SELECT COUNT(*) FROM forever_character_location;", database).stdout.strip() == "4"

    db.run(f"CREATE USER '{user}'@'localhost' IDENTIFIED BY '{password}';"
           f"GRANT SELECT ON {database}.forever_character_roster TO '{user}'@'localhost';"
           f"GRANT SELECT ON {database}.forever_character_location TO '{user}'@'localhost';")
    grants = db.run(f"SHOW GRANTS FOR '{user}'@'localhost';").stdout
    assert grants.count("GRANT SELECT ON") == 2 and "ALL PRIVILEGES" not in grants
    assert "forever_character_roster" in grants and "forever_character_location" in grants
    env.update(AF_ROSTER_TEST_DATABASE=database, AF_ROSTER_TEST_USER=user, AF_ROSTER_TEST_PASSWORD=password)
