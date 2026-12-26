-- Merithra, Caelestrasz and Arygos take off in "A Pawn on the Eternal Board"
DELETE FROM `creature_template_movement` WHERE (`CreatureId` IN (15378, 15379, 15380));
INSERT INTO `creature_template_movement` (`CreatureId`, `Ground`, `Swim`, `Flight`, `Rooted`, `Chase`, `Random`, `InteractionPauseTimer`) VALUES
(15378, 1, 1, 1, 0, 0, 0, NULL),
(15379, 1, 1, 1, 0, 0, 0, NULL),
(15380, 1, 1, 1, 0, 0, 0, NULL);

-- Their spawns in Ahn'Qiraj stand on the floor
DELETE FROM `creature_movement_override` WHERE (`SpawnId` IN (87561, 87562, 87563));
INSERT INTO `creature_movement_override` (`SpawnId`, `Ground`, `Swim`, `Flight`, `Rooted`, `Chase`, `Random`, `InteractionPauseTimer`) VALUES
(87561, NULL, NULL, 0, NULL, NULL, NULL, NULL),
(87562, NULL, NULL, 0, NULL, NULL, NULL, NULL),
(87563, NULL, NULL, 0, NULL, NULL, NULL, NULL);
