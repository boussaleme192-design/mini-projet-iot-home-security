# Architecture détaillée

## 1. Vue logique

Le système est organisé en **3 zones de sécurité** isolées par le firewall Cisco ASA,
plus une zone extérieure (Internet) :

| Zone | Subnet | Security-level ASA | Rôle |
|---|---|---|---|
| Outside | 200.0.0.0/30 | 0 | Connexion à Internet (NAT/PAT) |
| **IoT** | 192.168.10.0/24 | 10 | Capteurs PIR + ESP32 (WiFi WPA2) |
| **Server** | 192.168.20.0/24 | 50 | API Flask + base SQLite |
| **Admin** | 192.168.30.0/24 | 100 | Poste d'administration |

La logique du firewall :

- Trafic d'une zone à security-level **plus haut** vers une **plus basse** : autorisé par
  défaut, NATé si nécessaire.
- Sens **bas → haut** : bloqué, sauf si une ACL explicite autorise des flux nominaux.

L'ACL `IOT_IN` (appliquée en entrée sur l'interface `iot`) :

```
permit tcp  192.168.10.0/24 host 192.168.20.10 eq 443     # HTTPS API
permit tcp  192.168.10.0/24 host 192.168.20.10 eq 80      # HTTP fallback
permit udp  192.168.10.0/24 any eq 53                     # DNS
permit icmp 192.168.10.0/24 host 192.168.20.10            # debug ping
deny   ip   any any                                       # tout le reste bloqué
```

Conséquence : un ESP32 ne peut joindre **que** l'API-SERVER, et **uniquement** sur les
ports HTTPS/HTTP. Toute tentative de pivot vers le poste admin (192.168.30.10) ou un
autre subnet est bloquée et journalisée par l'ASA.

## 2. Vue applicative

```
+--------------------+         +-------------------------+
|  ESP32 (Wokwi)     |  HTTPS  | Flask app.py            |
|  - PIR HC-SR501    | ------> |  - /api/alert (POST)    |
|  - WiFi WPA2/AES   |  TLS    |     X-API-Key header    |
|  - HTTP client     | (1.2)   |     JSON body           |
|  - X-API-Key header|         |  - /login, /logout      |
+--------------------+         |  - /dashboard, /alerts, |
                               |    /sensors             |
                               |  - SQLite 3 (file)      |
                               +-------------------------+
                                        |
                                   admin via TLS
                                        v
                               +-------------------+
                               | Navigateur Admin  |
                               +-------------------+
```

### Schéma de la base de données

```sql
users(id, username UNIQUE, password_hash, role, created_at)
sensors(id, name UNIQUE, location, last_seen, status)
alerts(id, sensor_name, sensor_location, event_type,
       raw_value, severity, received_at, source_ip)
```

Index : `idx_alerts_received_at` (recherche chronologique du dashboard) et
`idx_alerts_sensor` (filtres par capteur).

### Flux d'une alerte

1. PIR détecte un mouvement → `digitalRead(13) == HIGH`.
2. L'ESP32 anti-rebond pendant 5 s puis allume LED + buzzer brièvement.
3. Construit un JSON :
   ```json
   {"sensor":"ESP1","location":"Salon","event":"motion",
    "severity":"high","value":1,"uptime_s":315}
   ```
4. `WiFiClientSecure.setInsecure()` (acceptation du cert auto-signé du serveur de démo).
5. `HTTPClient.POST(...)` avec `X-API-Key`.
6. Le serveur Flask :
   - Valide la clé en temps constant (`secrets.compare_digest`).
   - Crée le capteur s'il n'existe pas encore.
   - Met à jour `sensors.last_seen` et `sensors.status = 'online'`.
   - Insère la ligne dans `alerts`.
7. Le dashboard (JS `setInterval(5000)`) fait `GET /api/alerts` et rafraîchit le tableau.

## 3. Choix techniques justifiés

| Choix | Pourquoi |
|---|---|
| Flask plutôt que FastAPI | Plus pédagogique, sync simple, suffisant pour la charge IoT |
| SQLite plutôt que Postgres | Zéro setup, fichier portable, plus que largement assez pour démo |
| bcrypt plutôt que PBKDF2/Argon2 | Standard Web, supporté par toutes les libs, coût ajustable |
| Self-signed cert | Démontre TLS de bout-en-bout sans dépendre d'une PKI |
| API Key plutôt que JWT | ESP32 a des ressources limitées ; rotation facile via `.env` |
| Bootstrap 5 (CDN) | Look professionnel sans build front |
| Wokwi plutôt que vraie carte | Reproductible, démontrable sans matériel physique |

## 4. Limites assumées

- Le certificat auto-signé n'est **pas** vérifié côté ESP32 (`setInsecure()`). En
  production il faudrait soit installer la CA dans le firmware via `setCACert(...)`, soit
  utiliser un cert Let's Encrypt avec validation pleine.
- L'API key est partagée entre tous les ESP32. Un compromis acceptable pour une démo ; en
  production on émettrait une clé par capteur et on rotaterait via un endpoint signé.
- L'ASA dans Packet Tracer n'est qu'un sous-ensemble fonctionnel d'un vrai ASA. Certaines
  commandes (`ssh version 2`, `aaa authentication http console`, gestion fine SSH) ne sont
  pas supportées par la version simulée 9.6(1).
