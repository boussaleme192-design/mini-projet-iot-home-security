# Mini Projet 4 — Système de détection d'intrusion à domicile

> **Domaine** : Sécurité — **Technologies** : Packet Tracer + Firewall ASA + ESP32 (Wokwi) + Flask
> **Auteur** : BOUSSALEM ELMEHDI

---

## Vue d'ensemble

Le système détecte toute intrusion dans la maison à l'aide de capteurs de mouvement PIR
connectés à des ESP32. Lorsqu'une intrusion est détectée, une alerte chiffrée (HTTPS + API
Key) est envoyée à un serveur Flask central qui:
- l'enregistre dans une base SQLite,
- déclenche une alarme (LED + buzzer côté ESP32, badge "live" côté dashboard),
- affiche les événements en temps réel dans un tableau de bord protégé par mot de passe
  (bcrypt) et accessible uniquement aux administrateurs.

Le projet **Packet Tracer** simule l'infrastructure réseau (firewall ASA, ACLs, NAT,
zones IoT / Server / Admin) qui isole et protège le trafic IoT.

```
+----------+      WiFi (WPA2-PSK/AES)     +--------+      VLAN/IP      +------+
| ESP32    |  ---------------------------> | AP IoT |  ---------------> | ASA  |
| + PIR    |                               +--------+                   +------+
+----------+                                                              |
                                                                          | ACL : permit
                                                                          |  iot -> server:443
                                                                          v
                                                              +-------------------+
                                                              | Flask API + DB    |
                                                              | HTTPS / bcrypt    |
                                                              | Dashboard Web     |
                                                              +-------------------+
                                                                       ^
                                                                       | (admin VLAN)
                                                                       |
                                                                  +----------+
                                                                  | ADMIN-PC |
                                                                  +----------+
```

---

## Structure du dépôt

```
mini-projet-4/
├── README.md                          Ce guide
├── CONFIG-COMPLETE.md                 Toutes les configs Packet Tracer (ASA, switches, AP, IPs)
├── server/                            Serveur Flask (Python)
│   ├── app.py                         Application web + API
│   ├── generate_cert.py               Génère un cert TLS auto-signé
│   ├── seed_admin.py                  Crée la DB SQLite et le compte admin
│   ├── requirements.txt
│   ├── .env.example                   Modèle de variables d'environnement
│   ├── templates/                     Vues Jinja (Bootstrap 5.3)
│   └── static/style.css
├── esp32-wokwi/                       Code firmware Arduino
│   ├── intrusion-sensor.ino
│   ├── diagram.json                   Schéma de câblage (Wokwi)
│   ├── wokwi.toml
│   └── libraries.txt
└── docs/
    ├── architecture.md
    ├── tests-securite.md
    └── presentation.md
```

---

## 1. Phase réseau (Packet Tracer)

Suis le fichier [`CONFIG-COMPLETE.md`](./CONFIG-COMPLETE.md). Il contient :

| Section | Contenu |
|---|---|
| 1 | Plan d'adressage (IoT / Server / Admin / Outside) |
| 2 | Plan de câblage physique |
| 3 | Config ASA complète (interfaces, ACL, NAT, DHCP) |
| 4-6 | Config des 3 switches (Switch-IoT, Switch-Server, Switch-Admin) |
| 7 | AccessPoint (SSID `IoT_Sensors`, WPA2-PSK/AES) |
| 8-9 | API-SERVER et ADMIN-PC (IPs statiques) |
| 10-11 | PIR et ESP32 dans Packet Tracer |
| 13 | Tests de validation (pings inter-zones) |

À la fin de la Phase 1, les pings suivants doivent fonctionner / échouer comme prévu :

| Source → Destination | Résultat attendu | Pourquoi |
|---|---|---|
| PIR → API-SERVER (`192.168.20.10`) | **OK** | ACL `permit icmp ... host 192.168.20.10` |
| PIR → ADMIN-PC (`192.168.30.10`) | **Bloqué** | ACL `deny ip any any` en fin de IOT_IN |
| ADMIN-PC → API-SERVER | **OK** | Security-level 100 → 50 (autorisé par défaut) |

---

## 2. Phase serveur (Flask + HTTPS + SQLite)

### Prérequis

- Python ≥ 3.10
- `pip`

### Installation

```bash
cd server
python -m venv .venv
source .venv/bin/activate            # Linux / macOS
# .venv\Scripts\activate            # Windows PowerShell

pip install -r requirements.txt
cp .env.example .env
```

Édite ensuite `.env` et **change au moins** :

- `SECRET_KEY` (clé de session Flask, longue chaîne aléatoire)
- `API_KEY` (clé partagée avec les ESP32, recopie-la dans `intrusion-sensor.ino`)
- `ADMIN_PASSWORD` (mot de passe administrateur du dashboard)

### Génération du certificat TLS auto-signé

```bash
python generate_cert.py
# -> cert.pem + key.pem, valides 365 jours
```

### Initialisation de la base SQLite

```bash
python seed_admin.py
# -> intrusion.db avec un utilisateur admin (lu depuis .env)
```

### Démarrage du serveur

```bash
python app.py
# Serveur sur https://0.0.0.0:5443
```

Ouvre `https://localhost:5443/` dans ton navigateur (accepte l'exception de sécurité due
au certificat auto-signé), connecte-toi avec les identifiants admin → tu arrives sur le
dashboard.

### Exposition pour Wokwi (optionnel)

Le simulateur Wokwi tourne en ligne et ne peut pas joindre `localhost` directement. Pour
que les ESP32 simulés envoient leurs alertes, expose ton serveur :

```bash
# Option A — ngrok (le plus simple)
ngrok http https://localhost:5443

# Option B — cloudflared
cloudflared tunnel --url https://localhost:5443
```

Copie l'URL HTTPS publique dans `intrusion-sensor.ino` (variable `SERVER_URL`).

---

## 3. Phase ESP32 (Wokwi)

### Méthode A — Wokwi en ligne (recommandée)

1. Va sur https://wokwi.com/projects/new/esp32
2. Dans l'éditeur, colle le contenu de [`esp32-wokwi/intrusion-sensor.ino`](./esp32-wokwi/intrusion-sensor.ino) dans `sketch.ino`.
3. Onglet `diagram.json` : remplace le contenu par celui de [`esp32-wokwi/diagram.json`](./esp32-wokwi/diagram.json).
4. Onglet `Library Manager` : ajoute `ArduinoJson` (version 7.x).
5. Édite les variables en haut du sketch :
   - `WIFI_SSID` / `WIFI_PASSWORD` → laisse `Wokwi-GUEST` / vide pour la simulation.
   - `SERVER_URL` → l'URL HTTPS de ton tunnel (ngrok) **+ `/api/alert`**.
   - `API_KEY` → la même valeur que dans `server/.env`.
   - `SENSOR_NAME` / `SENSOR_LOCATION` → `ESP1` / `Salon - rez-de-chaussee`.
6. Clique sur le bouton **▶ Play**. Dans le moniteur série tu dois voir :
   ```
   [wifi] Connected. IP=10.13.37.2 RSSI=-50
   ```
7. Clique sur le capteur PIR dans la simulation → bascule "Motion detected" → la LED
   rouge s'allume, le buzzer bipe, le serveur reçoit l'alerte. Va voir le dashboard.

### Méthode B — Wokwi VSCode (avancée, pour tester sans ngrok)

Avec l'extension Wokwi pour VSCode tu peux exécuter la simulation localement et accéder
à `localhost`. Voir https://docs.wokwi.com/vscode/getting-started.

### Pour la démo finale (plusieurs capteurs)

Lance le sketch deux fois (deux onglets Wokwi) avec des `SENSOR_NAME` différents (`ESP1`
et `ESP2`). Les deux apparaîtront dans l'onglet **Capteurs** du dashboard.

---

## 4. Tests de validation bout-en-bout

| # | Test | Procédure | Résultat attendu |
|---|---|---|---|
| T1 | Connexion admin OK | Aller sur `/login`, taper bon mot de passe | Redirection vers `/dashboard` |
| T2 | Connexion admin KO | Mauvais mot de passe | Message "Identifiants invalides" |
| T3 | Alerte ESP → DB | Déclencher PIR sur Wokwi | Nouvelle ligne dans `/alerts`, badge live |
| T4 | API sans clé | `curl -k -X POST https://localhost:5443/api/alert` | HTTP 401 |
| T5 | API mauvaise clé | `curl -k -H "X-API-Key: wrong" ...` | HTTP 401 |
| T6 | API bonne clé | `curl -k -H "X-API-Key: <clé>" ... -d '{"sensor":"ESP1","event":"motion"}'` | HTTP 201 + ligne créée |
| T7 | TLS actif | Inspecter le certificat dans le navigateur | Auto-signé, CN `intrusion-server.local` |
| T8 | Mot de passe hashé | `sqlite3 intrusion.db "SELECT password_hash FROM users"` | Hash bcrypt (`$2b$12$...`) |
| T9 | Firewall — IoT → Server autorisé | Packet Tracer : ping `PIR-02 → 192.168.20.10` | OK |
| T10 | Firewall — IoT → Admin bloqué | Packet Tracer : ping `PIR-02 → 192.168.30.10` | KO |

Voir [`docs/tests-securite.md`](./docs/tests-securite.md) pour le détail.

---

## 5. Sécurité — fonctionnalités présentes

- **Couche réseau** : ACL ASA isole IoT de Admin, NAT/PAT vers l'extérieur, port-security
  désactivé uniquement sur le port de l'AP (pour permettre plusieurs MACs).
- **Couche transport** : HTTPS auto-signé (TLS 1.2+) côté serveur.
- **Couche application** :
  - Authentification admin par mot de passe **bcrypt** (`gensalt()` → coût 12 par défaut).
  - Session Flask avec cookie `HttpOnly`, `Secure`, `SameSite=Lax`.
  - Endpoint ESP32 protégé par **API Key** comparée en temps constant
    (`secrets.compare_digest`).
- **Bonnes pratiques** :
  - `SECRET_KEY` aléatoire stockée hors du dépôt (`.env` git-ignoré).
  - Aucune information sensible loguée.
  - `setInsecure()` documenté côté ESP32 (à remplacer par `setCACert` en production).

---

## 6. Pour la soutenance

Voir [`docs/presentation.md`](./docs/presentation.md) pour un fil conducteur de démo
(5 min) et la liste des points à montrer au jury.

---

## Licence

Mini-projet pédagogique - tous droits réservés - © 2026 BOUSSALEM ELMEHDI
