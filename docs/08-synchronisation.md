# 8. Stratégie de synchronisation temps réel

## 8.1 Répartition des cœurs (rappel et justification)

Voir [02](02-architecture-logicielle.md) §2.2 pour la répartition Core 0 (comms) / Core 1 (moteur). Justification technique : sur ESP32-S3, la pile Wi-Fi (quand elle est utilisée) est déjà épinglée en interne par ESP-IDF sur le cœur PRO_CPU (Core 0) ; épingler explicitement le moteur temps réel sur APP_CPU (Core 1) via `vTaskCreatePinnedToCore` (pour les tâches non-ISR du moteur) évite que le trafic réseau ou la pile USB ne partage le même cœur que le chemin critique — y compris en termes de pollution du cache d'instructions/données.

**Implémenté depuis le 2026-09-18** (`firmware/hal/esp32s3/example_app/main/main.c`), et non plus seulement prévu. La tâche `tf_engine` est créée par `xTaskCreateStaticPinnedToCore(..., core 1)` et est **seule propriétaire** du `Scheduler` : les ISR (alarme GPTimer, front GPIO) ne font que poster un événement sur une file statique, elles n'appellent plus `scheduler_on_timer_tick`/`scheduler_on_input_event` directement. Un mutex statique à héritage de priorité protège tout accès au `Scheduler`/`Graph`, parce que la tâche USB du Core 0 les mute (`UPLOAD_PROGRAM` remplace la table de nœuds, `STOP` libère tous les contextes) pendant que le moteur les avance — `usb_transport.c` reçoit pour cela des hooks `lock`/`unlock` et reste agnostique du moteur.

Avant cette bascule, le moteur tournait *dans* l'ISR du GPTimer, donc `exec()` appelait `rmt_transmit()` en contexte d'interruption : deux impulsions enchaînées sur un même canal après un fan-out et un délai bloquaient la carte entièrement (RESET physique obligatoire). Le chemin d'émission du driver RMT n'est pas ISR-safe quand le canal est encore occupé. Cette disposition violait aussi §8.6 (les `ensure_*_configured()` paresseux allouaient depuis l'IRQ) et laissait la course Core 0 / ISR sans aucun verrou.

Conséquence de latence assumée : le scheduler est avancé quelques microsecondes après l'échéance (un changement de contexte sur un cœur qui n'a rien d'autre à faire) au lieu de l'être dans l'interruption. La temporisation fine reste dans les périphériques (GPTimer/RMT/MCPWM), donc c'est la décision du *prochain* bloc qui est décalée, pas la forme d'onde. Un garde-fou est nécessaire côté réarmement : une échéance déjà dépassée au moment d'armer le GPTimer ne redéclencherait qu'au repli du compteur (~71 min), la tâche doit donc détecter ce cas et réavancer immédiatement.

## 8.2 Stabilité de l'horloge pendant l'exécution

Le driver GPTimer acquiert un verrou de gestion d'énergie lorsqu'il utilise la source APB, garantissant que la fréquence ne varie pas pendant l'utilisation du timer (fait documenté, voir [07](07-timing-esp32s3.md) §7.2). Il faut néanmoins, au niveau applicatif :

- désactiver ou verrouiller explicitement le scaling dynamique de fréquence du CPU (`esp_pm`) pendant qu'une séquence est `RUNNING`, pour éviter toute transition de fréquence CPU qui affecterait la latence d'exécution logicielle (indépendamment de la stabilité du timer matériel lui-même) ;
- documenter, une fois mesuré (Phase 7), l'effet résiduel du Wi-Fi/BLE actif sur le jitter, plutôt que de supposer qu'ils sont neutres.

## 8.3 Sémantique de jonction (fan-in) pour les branches parallèles

L'exemple à deux vannes de la demande (§4) exige qu'un nœud `WAIT PHOTOGATE` placé après deux branches parallèles (`VALVE 1` et `VALVE 2`, durées différentes) attende la convergence des deux avant de continuer. Ceci doit être un comportement de nœud **explicite et documenté**, pas un effet de bord du graphe :

```mermaid
flowchart TB
    START --> V1[VALVE 1 ON]
    START --> V2[VALVE 2 ON]
    V1 --> D1["DELAY 20ms"] --> OFF1["VALVE 1 OFF"]
    V2 --> D2["DELAY 35ms"] --> OFF2["VALVE 2 OFF"]
    OFF1 --> JOIN["JOIN (implicite si 2 arêtes entrantes)"]
    OFF2 --> JOIN
    JOIN --> WAIT["WAIT PHOTOGATE"]
```

Règle retenue : un nœud avec **plusieurs arêtes entrantes** est automatiquement un point de jonction — le scheduler ([06](06-moteur-de-blocs.md) §6.2) place son contexte en `WAITING_JOIN` jusqu'à ce que toutes les branches amont soient arrivées au moins une fois. Ce comportement doit être validé explicitement à la compilation ([05](05-format-programme.md) §5.4) : le GUI doit visuellement distinguer un nœud de jonction d'un nœud simple, pour que l'utilisateur ne le crée jamais par erreur.

**Mise à jour 2026-09-18** : les jonctions sont désormais de deux natures, pas une seule. La règle ci-dessus (barrière -- attendre **toutes** les branches) reste le comportement par défaut de tout bloc à jonction. Un unique bloc dédié, `MERGE`/« Convergence » ([11](11-reference-blocs.md) §11.2), inverse ce comportement : la première branche arrivée continue immédiatement, les suivantes de la même passe sont silencieusement absorbées. Motivé par un besoin réel où l'ordre d'arrivée des branches ne doit **pas** bloquer la suite (deux branches Vanne+Délai de durées différentes qui doivent juste « converger, peu importe laquelle finit en premier »). Ce n'est pas un remplacement du mécanisme de barrière -- c'est un second mode explicite, réservé à ce bloc, qui coexiste avec lui.

## 8.4 Référentiel temporel unique — éviter la dérive relative

Pour deux branches parallèles avec des délais différents (20 ms et 35 ms), programmer chaque délai comme "relatif à l'instant où mon branche l'atteint" est correct **uniquement si les deux branches démarrent au même instant t0**. Le scheduler doit donc :

1. Capturer un **timestamp t0 commun** (lu sur la base de temps unique définie en [07](07-timing-esp32s3.md) §7.7) au moment où un nœud fan-out (`START`, ou tout nœud à plusieurs arêtes sortantes) est exécuté.
2. Programmer chaque alarme de branche comme une **cible absolue** (`t0 + durée`), pas comme "durée à partir de maintenant" recalculée à chaque étape — ce qui éliminerait toute erreur d'accumulation entre les étapes logicielles intermédiaires de chaque branche.

## 8.5 Priorités d'interruption

Les ISR liées au chemin temps réel (alarme GPTimer, front GPIO photogate, fin de séquence RMT) doivent recevoir une priorité d'interruption supérieure à toute ISR liée aux communications (USB CDC, futur Wi-Fi/BLE). Ceci doit être fixé explicitement dans la configuration ESP-IDF (`ESP_INTR_FLAG_LEVELx`) et non laissé à la valeur par défaut, puis vérifié à la mesure (Phase 7) par un test de charge combiné (upload de logs en continu pendant une séquence temporisée active).

## 8.6 Aucun appel bloquant sur le chemin critique

Contrainte de conception stricte pour le code du scheduler et des exécuteurs de blocs ([06](06-moteur-de-blocs.md) §6.4) : ni `vTaskDelay`, ni boucle d'attente active, ni allocation dynamique (`malloc`/`new`) sur le chemin exécuté entre la réception d'une IRQ et le prochain armement matériel. Toute latence introduite à cet endroit se répercute directement sur le jitter mesuré en Phase 7.
