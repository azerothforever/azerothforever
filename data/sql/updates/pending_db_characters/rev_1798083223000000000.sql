-- Independent modern character roster. No migration of existing legacy characters or initial data.
CREATE TABLE IF NOT EXISTS forever_character_roster (
    realm_address INT UNSIGNED NOT NULL,
    bnet_account_id BIGINT UNSIGNED NOT NULL,
    game_account_id INT UNSIGNED NOT NULL,
    game_region INT UNSIGNED NOT NULL,
    guid BINARY(16) NOT NULL,
    name VARBINARY(63) NOT NULL,
    race TINYINT UNSIGNED NOT NULL,
    character_class TINYINT UNSIGNED NOT NULL,
    sex TINYINT UNSIGNED NOT NULL,
    level TINYINT UNSIGNED NOT NULL,
    slot_position SMALLINT UNSIGNED NOT NULL,
    PRIMARY KEY (realm_address, guid),
    KEY idx_forever_roster_owner (bnet_account_id, game_account_id, realm_address, game_region, slot_position, guid),
    CHECK ((realm_address >> 24) <> 0 AND ((realm_address >> 16) & 255) <> 0 AND (realm_address & 65535) <> 0),
    CHECK (bnet_account_id > 0 AND game_account_id > 0 AND game_region BETWEEN 1 AND 255),
    CHECK (ORD(SUBSTRING(guid, 16, 1)) <> 0 AND OCTET_LENGTH(name) BETWEEN 1 AND 63),
    CHECK (race BETWEEN 1 AND 127 AND character_class BETWEEN 1 AND 127 AND sex <= 1 AND level >= 1)
) ENGINE=InnoDB;
