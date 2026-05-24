# Soutenance — fil conducteur (5 à 7 minutes)

## Préparation avant de passer

1. Lancer le serveur Flask :
   ```bash
   cd server && source .venv/bin/activate && python app.py
   ```
2. Lancer ngrok dans un autre terminal :
   ```bash
   ngrok http https://localhost:5443
   ```
3. Avoir Packet Tracer ouvert avec le `.pkt` final.
4. Avoir 2 onglets Wokwi prêts (`ESP1` et `ESP2` configurés avec l'URL ngrok).
5. Avoir le navigateur ouvert sur `https://localhost:5443/login`.
6. Connecté en admin : `admin` / `Admin@123`.

## Plan de la démo

### 1. Contexte (1 min)
- Rappel du domaine : sécurité résidentielle, IoT.
- Problématique : comment détecter une intrusion à distance, en garantissant qu'aucune
  entité non autorisée ne puisse pivoter de la zone IoT vers la zone admin.

### 2. Architecture (1 min)
- Schéma rapide : ESP32 + PIR → AP WiFi WPA2 → Switch → ASA → Serveur Flask.
- Trois zones isolées : IoT (sec-lvl 10), Server (50), Admin (100).
- Justifier : "le PIR ne peut joindre QUE le port 443 de l'API ; tout le reste est bloqué
  par l'ACL `IOT_IN`."

### 3. Démo réseau dans Packet Tracer (1.5 min)
- Lancer 4 pings depuis la PDU List :
  - `PIR-02 → API-SERVER (192.168.20.10)` → **Successful**.
  - `PIR-02 → ADMIN-PC (192.168.30.10)` → **Failed** : "L'ACL bloque la tentative
    d'élévation".
  - `ADMIN-PC → API-SERVER` → **Successful** : "l'admin a le security-level le plus haut".
  - `ESP1 → ESP2` → **Successful** : "trafic intra-IoT autorisé".
- Montrer `show access-list IOT_IN` pour visualiser les compteurs de hits.

### 4. Démo IoT (Wokwi → Flask) (2 min)
- Onglet Wokwi `ESP1` : cliquer **Play** → moniteur série montre `Connected. IP=...`.
- Cliquer sur le capteur PIR → `Motion detected!` → LED rouge + buzzer.
- Basculer vers le navigateur dashboard → la nouvelle alerte apparaît au prochain refresh
  (5 s) en haut du tableau.
- Lancer l'`ESP2` : montrer qu'on a maintenant 2 capteurs en ligne (page `/sensors`).

### 5. Démo sécurité (1 min)
- Dans un terminal :
  ```bash
  curl -k -X POST https://localhost:5443/api/alert \
      -H "Content-Type: application/json" \
      -d '{"sensor":"INTRUS","event":"motion"}'
  ```
  → HTTP 401 ("invalid or missing API key").
- Puis ajouter `-H "X-API-Key: <clé>"` → HTTP 201, l'alerte arrive dans le dashboard.
- Montrer dans `sqlite3 intrusion.db` que `password_hash` commence par `$2b$12$...` :
  démontre que les mots de passe ne sont jamais stockés en clair.

### 6. Conclusion (30 s)
- Récapitulatif des 3 couches de sécurité : réseau (ACL), transport (TLS), application
  (bcrypt + API key).
- Mentions des limites assumées (cert auto-signé, clé API partagée).
- Améliorations possibles : authentification par certificat client (mTLS), rotation des
  clés via OAuth2 device flow, persistance Postgres, notifications SMS/email.

## Anticiper les questions du jury

- **Q : Pourquoi pas MQTT ?** R : MQTT TLS est plus IoT-orienté, mais ajoute un broker
  (Mosquitto) ; HTTPS POST est suffisant pour le débit (1 message / 5 s par capteur) et
  réutilise l'infrastructure web. Le projet pourrait migrer vers MQTT sans toucher au
  firewall (juste changer le port autorisé dans l'ACL de 443 à 8883).
- **Q : Et si l'attaquant remplace l'ESP32 par un device malveillant ?** R : Il doit
  d'abord rejoindre le WiFi WPA2 (clé pré-partagée). Il faut ensuite connaître l'API Key.
  Sans elle, l'API rejette en 401. Pour aller plus loin : auth client TLS (mTLS) ou clé
  par device émise par un service d'enrôlement.
- **Q : Le cert auto-signé est-il un problème de sécurité ?** R : Il assure le
  chiffrement (TLS 1.2+), mais pas l'authentification du serveur. Dans la version prod il
  faut un cert PKI (Let's Encrypt) avec validation pleine côté ESP (`setCACert`).
- **Q : Comment scaler ?** R : SQLite peut tenir plusieurs centaines de capteurs avec ce
  volume. Au-delà, on remplace par PostgreSQL + un broker MQTT et on met Flask derrière
  gunicorn + nginx.
