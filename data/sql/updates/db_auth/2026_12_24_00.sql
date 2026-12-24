-- DB update 2026_11_29_00 -> 2026_12_24_00
-- Modern AzerothForever local authentication. Keep legacy account/SRP/RBAC unchanged.
CREATE TABLE IF NOT EXISTS `forever_bnet_account` (
  `id` BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
  `login` VARCHAR(70) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
  `srp_version` TINYINT UNSIGNED NOT NULL DEFAULT 2,
  `srp_salt` BINARY(32) NOT NULL,
  `srp_verifier` VARBINARY(256) NOT NULL COMMENT 'Fixed-width big-endian modern SRP2 verifier',
  `enabled` TINYINT UNSIGNED NOT NULL DEFAULT 1,
  `created_at` DATETIME(6) NOT NULL COMMENT 'UTC',
  PRIMARY KEY (`id`),
  UNIQUE KEY `idx_forever_bnet_login` (`login`),
  CONSTRAINT `chk_forever_bnet_login` CHECK (CHAR_LENGTH(`login`) BETWEEN 7 AND 70 AND RIGHT(`login`, 6) = '@LOCAL' AND `login` = UPPER(`login`)),
  CONSTRAINT `chk_forever_bnet_srp_version` CHECK (`srp_version` = 2),
  CONSTRAINT `chk_forever_bnet_verifier_width` CHECK (OCTET_LENGTH(`srp_verifier`) = 256),
  CONSTRAINT `chk_forever_bnet_enabled` CHECK (`enabled` IN (0, 1))
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci COMMENT='Local modern BNet identity';

CREATE TABLE IF NOT EXISTS `forever_bnet_game_account` (
  `game_account_id` INT UNSIGNED NOT NULL,
  `bnet_account_id` BIGINT UNSIGNED NOT NULL,
  `display_name` VARCHAR(128) CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci NOT NULL,
  `region` TINYINT UNSIGNED NOT NULL,
  PRIMARY KEY (`game_account_id`),
  UNIQUE KEY `idx_forever_bnet_display_name` (`bnet_account_id`, `display_name`),
  CONSTRAINT `fk_forever_bnet_game_account` FOREIGN KEY (`game_account_id`) REFERENCES `account` (`id`) ON DELETE CASCADE,
  CONSTRAINT `fk_forever_bnet_game_identity` FOREIGN KEY (`bnet_account_id`) REFERENCES `forever_bnet_account` (`id`) ON DELETE CASCADE,
  CONSTRAINT `chk_forever_bnet_game_region` CHECK (`region` > 0),
  CONSTRAINT `chk_forever_bnet_display_name` CHECK (CHAR_LENGTH(`display_name`) > 0)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci COMMENT='Explicit local game-account authorization';

CREATE TABLE IF NOT EXISTS `forever_bnet_login_ticket` (
  `digest` BINARY(32) NOT NULL COMMENT 'SHA256 of opaque TC- token; never store plaintext',
  `bnet_account_id` BIGINT UNSIGNED NOT NULL,
  `issued_at` DATETIME(6) NOT NULL COMMENT 'UTC',
  `expires_at` DATETIME(6) NOT NULL COMMENT 'UTC',
  `consumed_at` DATETIME(6) DEFAULT NULL COMMENT 'UTC',
  `revoked_at` DATETIME(6) DEFAULT NULL COMMENT 'UTC',
  PRIMARY KEY (`digest`),
  KEY `idx_forever_ticket_account` (`bnet_account_id`),
  KEY `idx_forever_ticket_expiry` (`expires_at`),
  CONSTRAINT `fk_forever_ticket_identity` FOREIGN KEY (`bnet_account_id`) REFERENCES `forever_bnet_account` (`id`) ON DELETE CASCADE,
  CONSTRAINT `chk_forever_ticket_expiry` CHECK (`expires_at` > `issued_at` AND `expires_at` <= `issued_at` + INTERVAL 1 HOUR),
  CONSTRAINT `chk_forever_ticket_consumed` CHECK (`consumed_at` IS NULL OR (`consumed_at` >= `issued_at` AND `consumed_at` < `expires_at`)),
  CONSTRAINT `chk_forever_ticket_revoked` CHECK (`revoked_at` IS NULL OR `revoked_at` >= `issued_at`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci COMMENT='Bounded modern local login tickets';
