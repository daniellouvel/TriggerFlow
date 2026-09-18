# 7. Choix des timers et périphériques ESP32-S3

> **Avertissement méthodologique** (exigence explicite de la demande) : ce document liste uniquement des **capacités documentées** par Espressif (nombre de périphériques, largeur de compteur, options de configuration), avec sources. **Aucune valeur de précision, jitter ou latence n'est affirmée ici** — ces chiffres n'existent pas encore et seront produits par la campagne de mesure de la Phase 7, protocolée dans [09-strategie-test-timing.md](09-strategie-test-timing.md). Tout ce qui suit un ⚠️ est explicitement non documenté par Espressif et devra être mesuré.

## 7.1 Vue d'ensemble : quel périphérique pour quel bloc

| Bloc | Périphérique candidat | Pourquoi |
|---|---|---|
| DELAY (TIMER/TIMEOUT retirés, doublons) | GPTimer | Alarme matérielle one-shot/périodique, réveil du scheduler par IRQ (§7.2) |
| PULSE / sortie flash/caméra courte | RMT (TX) | Génère une forme d'onde temporisée de façon autonome, sans re-service CPU (§7.3) |
| PWM (bloc PWM générique) | MCPWM | Générateur PWM matériel dédié, dead-time géré en matériel (§7.4) |
| PHOTOGATE / capture de front précis | Module de capture MCPWM, ou RMT en réception | Horodatage matériel du front, indépendant de la latence d'ISR (§7.4/§7.3) |
| DIGITAL INPUT / OUTPUT génériques | GPIO standard ou GPIO dédié ("fast GPIO") | Simplicité pour les cas non critiques ; GPIO dédié si accès CPU direct nécessaire (§7.5) |
| ANALOG INPUT / PIEZO (seuillage logiciel) | ADC (SAR 12 bits) | Seul convertisseur analogique disponible sur le chip (§7.6) |

## 7.2 GPTimer (General Purpose Timer)

Faits documentés (ESP-IDF, driver `gptimer`) :

- L'ESP32-S3 dispose de **2 groupes de timers, 2 timers par groupe = 4 timers matériels généraux** au total.
- Largeur de compteur : "généralement pas moins de 54 bits" selon la documentation du driver.
- Source d'horloge sélectionnable : horloge APB (80 MHz par défaut) ou XTAL ; la résolution effective (`resolution_hz`) est dérivée de cette source par un diviseur configurable.
- Le driver gère lui-même le verrouillage de la fréquence via le power-management lock lorsque la source APB est sélectionnée, pour garantir que l'horloge de référence du timer ne varie pas pendant son utilisation (pertinent pour [08-synchronisation.md](08-synchronisation.md) §8.2).
- Support natif du mode alarme one-shot et périodique, avec mise à jour automatique de la valeur de comptage à l'instant de l'alarme, et possibilité de reprogrammer l'alarme depuis le contexte d'interruption.
- Recommandation explicite d'Espressif : **d'un point de vue pratique, il n'est pas recommandé de programmer une période d'alarme périodique inférieure à 5 µs** (contrainte logicielle de réarmement, pas une limite physique du compteur).

⚠️ Non documenté par Espressif, à mesurer en Phase 7 : jitter réel de l'alarme, latence entre l'IRQ matérielle et la reprise effective du scheduler (dépend de la priorité d'interruption et de la charge du cœur, voir [08](08-synchronisation.md)).

## 7.3 RMT (Remote Control Transceiver)

Faits documentés :

- L'ESP32-S3 possède **8 canaux RMT** (0 à 7) : les canaux 0-3 sont dédiés à l'émission (TX), les canaux 4-7 à la réception (RX).
- La résolution est configurable via la source d'horloge et un diviseur ; les exemples officiels utilisent typiquement une résolution de 1 MHz (tick = 1 µs), mais le paramètre `resolution_hz` permet une résolution plus fine selon la source d'horloge choisie.
- Chaque canal dispose d'un bloc mémoire dédié dont la taille (`mem_block_symbols`) est configurable, avec un minimum recommandé de 48 symboles.
- Usage prévu par Espressif : génération de signaux infrarouges/protocoles arbitraires, mais explicitement documenté comme "générateur de séquences à usage général" — pertinent pour générer une impulsion calibrée (FLASH, CAMERA TRIGGER) sans intervention CPU pendant la durée de l'impulsion.
- Côté réception, le RMT horodate les fronts en matériel dans sa mémoire dédiée, ce qui en fait un candidat pour capturer un front PHOTOGATE sans dépendre de la latence d'une ISR logicielle classique.
- Les deux champs de durée d'un `rmt_symbol_word_t` font **15 bits chacun** : un symbole isolé plafonne donc à 32 767 ticks (≈ 32,7 ms à 1 MHz) par niveau. Ce n'est pas une limite d'impulsion pour autant — une impulsion plus longue s'obtient en émettant un **train de symboles dont les deux moitiés sont hautes**, la sortie restant simplement assertée d'un symbole au suivant ; le driver réalimente le bloc mémoire en cours d'émission (ping-pong), donc le CPU n'intervient pas pendant la durée de l'impulsion. C'est ce que fait `hal_pulse_output()` depuis le 2026-09-18 ; auparavant la largeur était tronquée en silence à 32,7 ms, ce qui rendait une impulsion de vanne de 5 s totalement fictive. Le plafond restant (10 s, `TF_ESP32S3_PULSE_MAX_TICKS`) est un choix produit qui borne le tampon statique de symboles, pas une contrainte matérielle, et un dépassement est signalé (`ESP_LOGW`) au lieu d'être tronqué silencieusement.
- Il n'existe pas d'annulation par transaction : interrompre une impulsion en cours (`hal_pulse_abort()`, utilisé par STOP/RESET) passe par `rmt_disable()`/`rmt_enable()`, ce qui vide aussi ce qui était encore en file.

⚠️ À mesurer : résolution/jitter réels obtenus en pratique pour une impulsion RMT de 100 µs (cas d'usage FLASH de l'exemple gouttes d'eau), et précision de l'horodatage RX comparée à une capture GPIO/MCPWM classique. À mesurer également, ajouté le 2026-09-18 : la largeur électrique réelle d'une impulsion longue en train de symboles (une demande de 1 s donne-t-elle bien 1 s en sortie ?) et le niveau auquel la broche se stabilise après `hal_pulse_abort()`. Les deux demandent un oscilloscope ; côté logiciel, seul le fait que le driver accepte ces séquences sans erreur est vérifié.

## 7.4 MCPWM (Motor Control PWM)

Faits documentés :

- L'ESP32-S3 intègre **2 unités MCPWM**. Chaque unité dispose d'un diviseur d'horloge (prescaler), de **3 timers PWM**, de **3 opérateurs PWM**, et d'un **module de capture**.
- Les opérateurs génèrent la forme d'onde à partir des références temporelles fournies par les timers ; plusieurs opérateurs peuvent partager un même timer (signaux synchronisés) ou en utiliser des différents (signaux indépendants). Les timers peuvent aussi être synchronisés entre eux.
- Le module de capture permet un horodatage matériel d'événements externes — candidat direct pour la capture précise d'un front PHOTOGATE indépendamment de la latence d'interruption logicielle.

⚠️ À mesurer : résolution effective de la capture MCPWM en conditions réelles, et comparaison avec la capture RMT (§7.3) pour trancher lequel des deux périphériques sera retenu pour le bloc PHOTOGATE en Phase 8.

## 7.5 GPIO standard et GPIO dédié ("fast GPIO")

Faits documentés :

- Le GPIO standard passe par la matrice GPIO / IO MUX et déclenche des interruptions logicielles classiques (latence dépendante de FreeRTOS, de la priorité d'interruption, et de la charge du cœur — non chiffrée par Espressif).
- L'ESP32-S3 supporte le **GPIO dédié** ("dedicated GPIO") : un groupe de GPIO ("bundle") manipulable directement par des instructions CPU, en contournant la matrice GPIO/IO MUX, ce qui permet un accès en un seul cycle CPU pour du bit-banging (protocoles logiciels type I2C/UART) ou du polling ultra-rapide.
- Une source secondaire (article technique référençant la documentation ESP-IDF) indique que l'ESP32-S2/S3, grâce à leur CPU cadencé jusqu'à 240 MHz, peuvent théoriquement atteindre des vitesses de bascule GPIO de l'ordre de 120 MHz en instructions CPU — **ceci est une borne théorique liée au débit d'instructions, pas une mesure de front électrique réel à la broche** (charge de la piste, capacité parasite, etc. non prises en compte).

⚠️ À mesurer : latence réelle front d'entrée → réaction logicielle (GPIO standard, ISR classique) ; latence réelle commande logicielle → front de sortie mesuré à l'oscilloscope, pour GPIO standard et pour GPIO dédié, dans les deux cas avec et sans activité Wi-Fi/BLE/USB (voir [09](09-strategie-test-timing.md)).

## 7.6 ADC

Faits documentés :

- L'ESP32-S3 intègre **2 convertisseurs analogique-numérique SAR 12 bits** (ADC1, ADC2), permettant des mesures sur un total de **20 broches** compatibles.
- La documentation ESP-IDF renvoie au manuel de référence technique pour les débits d'échantillonnage détaillés en mode continu/DMA ; ce point n'a pas été vérifié en profondeur à ce stade et doit être approfondi en Phase 6/8 avant de dimensionner le bloc ANALOG INPUT / PIEZO.
- Le SAR ADC de la famille ESP32 est connu pour nécessiter une calibration (API `esp_adc_cal`/`adc_cali`) pour une lecture en unités physiques fiables — à intégrer dès l'implémentation du bloc ANALOG INPUT, pas ajouté après coup.

## 7.7 Base de temps unique du moteur

Conséquence pour [06-moteur-de-blocs.md](06-moteur-de-blocs.md) §6.2 et [08-synchronisation.md](08-synchronisation.md) : le scheduler doit référencer **un seul** compteur matériel monotone (un GPTimer dédié à cet usage, ou `esp_timer` qui repose lui-même sur un timer matériel) comme horloge de référence pour convertir toutes les durées `DELAY`/`TIMER` en instants absolus. Les autres GPTimer/RMT/MCPWM utilisés pour des actions ponctuelles (impulsion, capture) restent synchronisés à cette même base au moment de leur armement, pour éviter toute dérive relative entre branches parallèles (cas des deux vannes de l'exemple §4 de la demande).

## Sources

- [GPTimer — ESP-IDF Programming Guide (ESP32-S3)](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/peripherals/gptimer.html)
- [RMT — ESP-IDF Programming Guide (ESP32-S3)](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/peripherals/rmt.html)
- [Dedicated GPIO — ESP-IDF Programming Guide (ESP32-S3)](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/peripherals/dedic_gpio.html)
- [ESP32-S3 Series Datasheet](https://www.espressif.com/sites/default/files/documentation/esp32-s3_datasheet_en.pdf) — sections MCPWM et ADC
- [ADC — ESP-IDF Programming Guide (ESP32-S3)](https://docs.espressif.com/projects/esp-idf/en/v4.4/esp32s3/api-reference/peripherals/adc.html)
