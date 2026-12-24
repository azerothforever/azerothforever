-- Explicit modern 71619 realm metadata; no default realm and no online state.
-- Verified client Cfg_SuperDistrict, Cfg_Configs, Cfg_Categories: docs/P2-REALM-DATA.md.
CREATE TABLE IF NOT EXISTS `forever_bnet_realm` (
  `realm_address` INT UNSIGNED NOT NULL COMMENT 'Packed region:8, site:8, realm:16',
  `game_region` TINYINT UNSIGNED NOT NULL COMMENT 'Explicit authorized game-account region; distinct from packed realm region',
  `client_build` INT UNSIGNED NOT NULL,
  `name` VARCHAR(128) CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci NOT NULL,
  `cfg_timezone` INT UNSIGNED NOT NULL,
  `cfg_category` INT UNSIGNED NOT NULL,
  `cfg_rules` INT UNSIGNED NOT NULL,
  `cfg_language` INT UNSIGNED NOT NULL,
  `content_set` INT UNSIGNED NOT NULL,
  `super_district` INT UNSIGNED NOT NULL,
  PRIMARY KEY (`realm_address`),
  KEY `idx_forever_realm_region_build` (`game_region`, `client_build`),
  CONSTRAINT `chk_forever_realm_address` CHECK ((`realm_address` >> 24) > 0 AND ((`realm_address` >> 16) & 255) > 0 AND (`realm_address` & 65535) > 0),
  CONSTRAINT `chk_forever_realm_game_region` CHECK (`game_region` > 0),
  CONSTRAINT `chk_forever_realm_build` CHECK (`client_build` = 71619),
  CONSTRAINT `chk_forever_realm_name` CHECK (OCTET_LENGTH(`name`) BETWEEN 1 AND 128),
  CONSTRAINT `chk_forever_realm_explicit_cfg` CHECK (`cfg_timezone` > 0 AND `cfg_language` > 0),
  CONSTRAINT `chk_forever_realm_rules` CHECK (`cfg_rules` BETWEEN 1 AND 14),
  CONSTRAINT `chk_forever_realm_category` CHECK (`cfg_category` BETWEEN 1 AND 52 OR `cfg_category` IN (55, 56, 58)
    OR `cfg_category` BETWEEN 159 AND 175 OR `cfg_category` BETWEEN 179 AND 199 OR `cfg_category` BETWEEN 201 AND 207),
  CONSTRAINT `chk_forever_realm_content_district` CHECK (
    (`super_district` = 1 AND `content_set` = 136) OR (`super_district` = 2 AND `content_set` = 137) OR
    (`super_district` = 3 AND `content_set` = 138) OR (`super_district` = 4 AND `content_set` = 140) OR
    (`super_district` = 5 AND `content_set` = 13) OR (`super_district` = 7 AND `content_set` = 156) OR
    (`super_district` = 14 AND `content_set` = 136) OR (`super_district` = 15 AND `content_set` = 139))
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci COMMENT='Explicit offline modern realm metadata';
