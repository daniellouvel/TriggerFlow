# Cahier des charges : bloc « Prise connectée »

Statut : **proposition, rien n'est codé** (2026-11-13). Objet : permettre au programme de commander une prise Wi-Fi (Shelly Plug ou équivalent) pour des charges lentes, par exemple une lumière de studio allumée à la fin de la séance et éteinte au début.

## 1. Besoin

Cas d'usage principal : pendant une séance de prise de vue, la lumière est éteinte quand la séquence démarre et rallumée quand elle se termine.

Hors périmètre de ce bloc : tout ce qui demande une précision de l'ordre de la milliseconde (vannes, flashs, déclencheur). Une commande réseau n'a pas une latence garantie et ne doit jamais se trouver sur le chemin temporel d'une séquence (voir `docs/07-timing-esp32s3.md` et la règle « timing jamais dépendant du PC ou du réseau » de `CLAUDE.md`).

## 2. Comportement attendu

- Le bloc `PRISE` a deux paramètres : l'**adresse** de la prise (IP ou nom local) et l'**action** (`on` ou `off`).
- Il s'exécute **sans attendre** la réponse : la séquence continue immédiatement (`EXEC_CONTINUE`). Il n'ajoute donc aucune durée au programme.
- La commande part dans une tâche de communication séparée, jamais dans le moteur temps réel.
- Le résultat (acquittement, délai, erreur) est écrit dans le journal.
- Si la prise ne répond pas, la séquence **continue**. L'échec est journalisé, il n'arrête pas le programme.

Exemple de programme :

```
START → PRISE(off) → … (séance) … → PRISE(on) → END
```

## 3. Côté carte (firmware)

- Nouveau bloc dans `block_registry.c`, avec une fonction `exec_plug` qui dépose une requête dans une file. Aucun appel réseau dans `exec_plug`.
- Nouvelle fonction HAL `hal_plug_set(address, on)`, implémentée sur l'ESP32-S3 (client HTTP ou MQTT) et en simulation dans `hal/mock` pour les tests.
- La tâche réseau tourne sur le cœur des communications (Core 0), comme TinyUSB. Elle n'accède pas au scheduler.
- Identifiants Wi-Fi : saisis **une fois par USB** par une nouvelle commande de protocole (`SET_WIFI`), gardés en mémoire non volatile. Ils ne figurent **jamais** dans le programme, qui peut être partagé.
- Nouveau type d'événement de journal (par exemple `plug`) pour le résultat : `value` = 1 si acquitté, 0 sinon ; le délai est horodaté.

## 4. Côté éditeur

- Nouveau bloc dans `blocks.ts` (catégorie « Sortie »), avec les champs adresse et action. Il doit être aligné sur le firmware (règle de `pc-editor/CLAUDE.md`).
- Champ adresse en texte libre, avec aide : « IP de la prise sur le réseau local ».
- Le chronogramme n'affiche pas ce bloc (pas de canal de broche). Il apparaît dans le journal.

## 5. Sécurité

- La prise commute une charge secteur. La règle de `CLAUDE.md` demande qu'aucun GPIO ne commande une charge directement : ici, la commande passe par le réseau et l'appareil de la prise, ce qui est un chemin différent, mais qui doit être documenté.
- **État au STOP** : à décider. Proposition : la prise ne change pas au STOP (on ne rallume pas une charge par surprise). Option : un état sûr configurable par prise, comme pour les sorties.
- Une prise hors ligne ne doit jamais bloquer la séquence ni la mise en sûreté.
- L'alimentation de la lumière doit rester coupée par un moyen indépendant du logiciel en cas de problème (ce que la prise ne remplace pas).

## 6. Tests

- **Hôte** : le mock enregistre les appels à `hal_plug_set`. Vérifier que la séquence atteint `END` à l'instant prévu, même si la prise est injoignable (le mock simule l'échec).
- **Matériel** : une prise sur le réseau local, un programme `START → PRISE(off) → DELAY 10 s → PRISE(on) → END`. Vérifier le délai réel reçu par la prise (écart mesuré dans le journal), la continuité de la séquence, et le comportement quand la prise est débranchée.
- **Mise en sûreté** : un STOP pendant la séquence ne doit pas bloquer, et la prise garde l'état prévu.

## 7. Questions ouvertes (à trancher avant de coder)

1. **Modèle exact de la prise** : **Shelly Plug S Gen1, confirmée** (2026-11-13) : `http://<IP>/relay/0?turn=on` et `http://<IP>/relay/0?turn=off` répondent sur le réseau local, après configuration Wi-Fi depuis `http://192.168.33.1`. Confirmation : le nom de la prise dans le routeur commence par `shellyplugs-` (Gen1) ou `shellyplusplugs-` (Gen2). Si c'est une Gen2, l'API est `http://<IP>/rpc/Switch.Set?id=0&on=true|false`.
2. **État au STOP** : inchangé (proposition) ou état sûr configurable ?
3. **Plusieurs prises** : une seule suffit-elle pour commencer ?
4. **Solution sans carte** : l'éditeur (ou l'application de bureau) peut envoyer la commande au START et au END. Plus simple, mais la séance dépend du PC. À garder comme solution de secours ?
5. **Calendrier** : ce bloc touche le Wi-Fi, qui n'est pas encore dans le firmware. À planifier avec la prochaine version du firmware, et à tester sur la carte en votre présence.
