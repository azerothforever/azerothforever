-- Independent modern world-position candidate; no legacy migration or default location.
CREATE TABLE IF NOT EXISTS forever_character_location (
    realm_address INT UNSIGNED NOT NULL,
    guid BINARY(16) NOT NULL,
    bnet_account_id BIGINT UNSIGNED NOT NULL,
    game_account_id INT UNSIGNED NOT NULL,
    game_region INT UNSIGNED NOT NULL,
    client_build INT UNSIGNED NOT NULL,
    map_id INT NOT NULL,
    position_x FLOAT NOT NULL,
    position_y FLOAT NOT NULL,
    position_z FLOAT NOT NULL,
    orientation FLOAT NOT NULL,
    revision BIGINT UNSIGNED NOT NULL,
    PRIMARY KEY (realm_address, guid),
    CHECK ((realm_address >> 24) <> 0 AND ((realm_address >> 16) & 255) <> 0 AND (realm_address & 65535) <> 0),
    CHECK (ORD(SUBSTRING(guid, 16, 1)) <> 0),
    CHECK (bnet_account_id > 0 AND game_account_id > 0 AND game_region BETWEEN 1 AND 255),
    CHECK (client_build = 71619 AND map_id >= 0 AND revision > 0)
) ENGINE=InnoDB;
