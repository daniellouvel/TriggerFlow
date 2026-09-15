# TriggerFlow — moteur d'exécution (Phase 3)

Implémentation initiale du moteur décrit dans [docs/06-moteur-de-blocs.md](../docs/06-moteur-de-blocs.md) : scheduler coopératif à contextes légers, table de descripteurs de blocs, HAL générique. Conforme à l'exigence de [docs/02-architecture-logicielle.md](../docs/02-architecture-logicielle.md) §2.1 : **le moteur est compilable et testable sans aucune dépendance à l'ESP32 ni au GUI.**

## Structure

```
firmware/
  engine/
    include/     hal.h, block.h, scheduler.h — les interfaces stables
    src/         scheduler.c (ordonnanceur), block_registry.c (catalogue de blocs)
  hal/
    mock/        implémentation hôte de hal.h, utilisée uniquement par les tests
  tests/         tests du moteur via mock HAL (aucune dépendance ESP-IDF)
```

Il n'y a **pas encore** de portage ESP32-S3 réel (pas de `hal/esp32s3/`) : ce n'est pas encore l'étape de la méthode ([docs/01-architecture-globale.md](../docs/01-architecture-globale.md), Phase 6 seulement, après le protocole et un test GPIO simple). Le portage viendra remplacer uniquement `hal/mock/` par une implémentation GPTimer/RMT/MCPWM/GPIO — `engine/` ne devra pas changer, c'est tout le sens de la séparation HAL (voir [docs/07-timing-esp32s3.md](../docs/07-timing-esp32s3.md)).

Note pour la Phase 6 : une installation ESP-IDF **v6.0** existe déjà sur cette machine de dev (`C:\esp\v6.0\esp-idf`, `export.ps1`/`export.bat` présents) — pas besoin de la réinstaller quand ce sera le moment.

## Compiler et lancer les tests

Aucun CMake/ESP-IDF nécessaire pour cette étape — un simple `gcc` hôte suffit :

```bash
firmware/tests/run.sh
```

(26 vérifications actuellement : séquence linéaire simple + séquence à deux branches parallèles avec jonction.)

## Ce qui est couvert par cette première version

- `scheduler.c` : contextes d'exécution (`ExecContext`), sémantique fan-out (une branche originale + une branche créée par appel de pool par sortie supplémentaire), sémantique de jonction fan-in (`in_edge_count > 1`, ne laisse passer que la dernière arrivée — [docs/08-synchronisation.md](../docs/08-synchronisation.md) §8.3), et le principe "armer et laisser faire le matériel" (`EXEC_WAIT_TIMER`/`EXEC_WAIT_INPUT` vs `EXEC_CONTINUE`, voir `hal_pulse_output`).
- `block_registry.c` : un sous-ensemble du catalogue (START, END, DELAY/TIMER, DIGITAL_OUTPUT/VALVE, WAIT_INPUT/PHOTOGATE, PULSE_OUTPUT/FLASH_TRIGGER) suffisant pour exécuter les deux exemples gouttes d'eau de la spec (séquence simple et séquence à deux vannes parallèles).
- `tests/test_linear_sequence.c` et `tests/test_parallel_branches.c` : rejouent ces deux exemples exacts et vérifient le comportement attendu, y compris le cas piège (la branche la plus rapide ne doit jamais franchir la jonction seule).

## Ce qui n'est pas encore couvert (prochaines étapes de la Phase 3)

- Le reste du catalogue de blocs (§3 de la spec initiale) : IF/COMPARE/AND/OR/NOT/COUNTER/VARIABLE/LOOP, ANALOG INPUT, PWM, etc.
- Le compilateur JSON → IR (`docs/05-format-programme.md` §5.4) : les graphes de test ci-dessus sont construits à la main en C, pas parsés depuis un fichier `.tfprog`. Ce compilateur arrive logiquement avec la Phase 4 (protocole/upload), quand il y a un flux entrant réel à compiler.
- Le portage `hal/esp32s3/` (GPTimer, RMT, MCPWM, GPIO) — Phase 6 de la méthode.
- Tout chiffre de timing réel — ce moteur n'a encore tourné que sur un mock hôte à ticks logiques ; aucune mesure d'oscilloscope n'existe avant la Phase 7 ([docs/09-strategie-test-timing.md](../docs/09-strategie-test-timing.md)).
