--
ALTER TABLE `mail` ADD INDEX `idx_expire_time` (`expire_time`);
ALTER TABLE `item_loot_storage` ADD INDEX `idx_containerGUID` (`containerGUID`);
