# Exemple ESP-IDF — moteur TriggerFlow sur ESP32-C3 (jetable)

Application ESP-IDF minimale qui compile `engine/`+`protocol/` (sans aucune modification) contre le HAL jetable [`hal_esp32c3_poc.c`](../hal_esp32c3_poc.c), pour prouver que le moteur portable s'exécute sur du vrai silicium avant même que la carte ESP32-S3 du projet soit disponible. Voir [../hal_esp32c3_poc.h](../hal_esp32c3_poc.h) et [firmware/README.md](../../../README.md) pour le contexte complet.

**À supprimer une fois `firmware/hal/esp32s3/` en place et validé.**

## Compiler et flasher

Nécessite ESP-IDF v6.0+ (`export.ps1` en PowerShell sur Windows ; `export.sh` a échoué à trouver le bon environnement Python dans Git Bash lors des tests) :

```powershell
& "C:\esp\v6.0\esp-idf\export.ps1"
cd firmware/hal/esp32c3_poc/example_app
idf.py set-target esp32c3
idf.py -p COMxx build flash monitor
```

Résultat obtenu le 2026-09-17 (voir [docs/09-strategie-test-timing.md](../../../../docs/09-strategie-test-timing.md) §9.4 pour toutes les réserves) : un DELAY de 5000 µs mesuré à 5004,08 µs en moyenne (écart-type 0,83 µs) sur 200 essais.
