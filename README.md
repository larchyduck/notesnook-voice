# Notesnook Voice

Watchapp **Pebble Time 2** : dicte une note sur ta montre, elle arrive dans [Notesnook](https://notesnook.com).

```
montre (dictée) → app Pebble sur le téléphone (PebbleKit JS) → Inbox API de Notesnook
```

- La transcription se fait **sur le téléphone** (modèle hors ligne de l'app Pebble), rien n'est envoyé à un service de reconnaissance vocale tiers.
- Les notes passent par l'[Inbox API](https://notesnook.com/help/inbox-api/getting-started) de Notesnook : elles arrivent chiffrées et apparaissent après synchronisation.
- Titre de la note : `Note vocale Pebble, AAAA-MM-JJ HH:MM`. Corps : le texte dicté.

## Fonctionnement

1. Lance l'app sur la montre : la dictée démarre toute seule.
2. Dicte, valide. La montre affiche « Envoyé dans Notesnook ! » et vibre.
3. `SELECT` : nouvelle note. `HAUT` / `BAS` : faire défiler un texte long.

Si l'envoi échoue (pas de réseau, clé refusée, clé absente), la note est **gardée sur le téléphone** et renvoyée automatiquement au prochain lancement de l'app, ou dès que la clé API est enregistrée. Si le téléphone ne répond pas du tout, `SELECT` renvoie la dernière note.

## Prérequis

- Une Pebble Time 2 (plateforme `emery`) et l'app Pebble sur Android.
- Dans l'app Pebble : **Réglages → Reconnaissance vocale**, mode « Local uniquement », puis télécharger un modèle dans « Gérer les modèles hors ligne ».
- Notesnook : activer l'Inbox API et créer une clé API (Paramètres → Inbox).
- Le [SDK Pebble](https://developer.repebble.com/sdk/) 4.44 ou plus récent.

## Installation

```bash
git clone https://github.com/larchyduck/notesnook-voice.git
cd notesnook-voice
pebble build
pebble install --phone <IP_DU_TELEPHONE>
```

Pour `pebble install --phone`, active la connexion développeur dans l'app Pebble (Réglages → Connectivité → connexion développeur via le réseau local), puis active **Dev Connection** dans le menu de la montre pour afficher l'adresse IP. Ce mode n'est pas sécurisé : à n'utiliser que sur un réseau de confiance.

Ensuite, dans l'app Pebble, ouvre les réglages de **Notesnook Voice** et colle ta clé API. Elle est stockée sur le téléphone, jamais dans le code.

## Limites connues

- Une note dictée est limitée à environ 1000 caractères (taille du tampon de dictée).
- Après un délai dépassé (réponse lente de Notesnook), la note est renvoyée : elle peut alors apparaître en double si la première requête avait en fait abouti.
- Les notes en attente ne repartent que quand l'app est relancée sur la montre.
- Testé uniquement sur Pebble Time 2.

## Licence

MIT, voir [LICENSE](LICENSE). Notesnook et son logo appartiennent à leurs propriétaires ; ce projet n'est pas affilié à Notesnook.
