# Mini Projet 4 — Configuration Complète

**Système de détection d'intrusion à domicile (Packet Tracer + Firewall + ESP32)**

---

## 1. Plan d'adressage IP

| Zone | Réseau | Masque | Gateway (ASA) | Devices |
|---|---|---|---|---|
| Outside (Internet) | 200.0.0.0/30 | 255.255.255.252 | ASA = 200.0.0.2, Cloud = 200.0.0.1 | Cloud-PT |
| **IoT** | 192.168.10.0/24 | 255.255.255.0 | 192.168.10.1 | AP, ESP1, ESP2, PIR-01, PIR-02 (DHCP 192.168.10.50-150) |
| **Server** | 192.168.20.0/24 | 255.255.255.0 | 192.168.20.1 | API-SERVER = 192.168.20.10 (statique) |
| **Admin** | 192.168.30.0/24 | 255.255.255.0 | 192.168.30.1 | ADMIN-PC = 192.168.30.10 (statique) |

---

## 2. Plan de câblage physique (Copper Straight-Through partout)

| De | Port | Vers | Port |
|---|---|---|---|
| ASA | G1/1 | Cloud-PT | Eth (port WAN) |
| ASA | G1/2 | Switch-IoT | Fa0/2 |
| ASA | G1/3 | Switch-Server | Fa0/2 |
| ASA | G1/4 | Switch-Admin | Fa0/2 |
| Switch-IoT | Fa0/4 | AccessPoint | Port 0 (filaire) |
| Switch-Server | Fa0/1 | API-SERVER | FastEthernet0 |
| Switch-Admin | Fa0/1 | ADMIN-PC | FastEthernet0 |

**Tous les autres devices (ESP, PIR) sont en WiFi sur l'AccessPoint** — pas de câble.

---

## 3. Configuration ASA (FIREWALL-ASA)

> Mot de passe enable: `cisco123` (à toi de définir, exemple ici)

Copie-colle **ce bloc entier** dans l'ASA après `enable` + `conf t`:

```
conf t
!
hostname FIREWALL-ASA
domain-name iot.local
!
enable password cisco123
!
! ========== INTERFACES ==========
interface GigabitEthernet1/1
 description Vers Cloud / Internet
 nameif outside
 security-level 0
 ip address 200.0.0.2 255.255.255.252
 no shutdown
!
interface GigabitEthernet1/2
 description Vers Switch-IoT
 nameif iot
 security-level 10
 ip address 192.168.10.1 255.255.255.0
 no shutdown
!
interface GigabitEthernet1/3
 description Vers Switch-Server
 nameif server
 security-level 50
 ip address 192.168.20.1 255.255.255.0
 no shutdown
!
interface GigabitEthernet1/4
 description Vers Switch-Admin
 nameif admin
 security-level 100
 ip address 192.168.30.1 255.255.255.0
 no shutdown
!
! ========== ROUTE PAR DEFAUT ==========
route outside 0.0.0.0 0.0.0.0 200.0.0.1 1
!
! ========== OBJETS RESEAU ==========
object network NET-IOT
 subnet 192.168.10.0 255.255.255.0
!
object network NET-SERVER
 subnet 192.168.20.0 255.255.255.0
!
object network NET-ADMIN
 subnet 192.168.30.0 255.255.255.0
!
object network API-SERVER
 host 192.168.20.10
!
! ========== NAT (PAT vers Internet) ==========
object network NET-IOT
 nat (iot,outside) dynamic interface
!
object network NET-SERVER
 nat (server,outside) dynamic interface
!
object network NET-ADMIN
 nat (admin,outside) dynamic interface
!
! ========== ACL IoT vers Server (CRITIQUE) ==========
access-list IOT_IN extended permit tcp 192.168.10.0 255.255.255.0 host 192.168.20.10 eq 443
access-list IOT_IN extended permit tcp 192.168.10.0 255.255.255.0 host 192.168.20.10 eq 80
access-list IOT_IN extended permit udp 192.168.10.0 255.255.255.0 any eq 53
access-list IOT_IN extended permit icmp 192.168.10.0 255.255.255.0 host 192.168.20.10
access-list IOT_IN extended deny ip any any
access-group IOT_IN in interface iot
!
! ========== ACL Server (sortant) ==========
access-list SERVER_IN extended permit ip 192.168.20.0 255.255.255.0 any
access-group SERVER_IN in interface server
!
! ========== Gestion ASA (depuis Admin) ==========
username admin password Admin@123 privilege 15
aaa authentication ssh console LOCAL
aaa authentication http console LOCAL
!
ssh 192.168.30.0 255.255.255.0 admin
ssh timeout 30
ssh version 2
crypto key generate rsa modulus 1024
!
http server enable
http 192.168.30.0 255.255.255.0 admin
!
! ========== DHCP pour zone IoT ==========
dhcpd address 192.168.10.50-192.168.10.150 iot
dhcpd dns 8.8.8.8
dhcpd lease 3600
dhcpd enable iot
!
! ========== Logging ==========
logging enable
logging buffered debugging
!
end
write memory
```

### Vérifications ASA
```
show running-config
show nameif
show running-config dhcpd
show interface ip brief
```

Tu dois voir 4 interfaces nommées (`outside`, `iot`, `server`, `admin`) et `dhcpd enable iot`.

---

## 4. Configuration Switch-IoT

```
enable
configure terminal
!
hostname Switch-IoT
!
banner motd # AUTHORIZED ACCESS ONLY - Intrusion Detection System #
!
line console 0
 password cisco
 login
 logging synchronous
!
line vty 0 4
 password cisco
 login
!
enable secret cisco123
!
! Mettre tous les ports en access VLAN 1 + portfast
interface range FastEthernet0/1 - 24
 switchport mode access
 switchport access vlan 1
 spanning-tree portfast
 no shutdown
!
interface FastEthernet0/2
 description Vers ASA G1/2
!
interface FastEthernet0/4
 description Vers AccessPoint
!
end
write memory
```

### Vérification
```
show interfaces status
```
Fa0/2 et Fa0/4 doivent être `connected`.

---

## 5. Configuration Switch-Server

```
enable
configure terminal
!
hostname Switch-Server
!
line console 0
 password cisco
 login
line vty 0 4
 password cisco
 login
enable secret cisco123
!
interface range FastEthernet0/1 - 24
 switchport mode access
 switchport access vlan 1
 spanning-tree portfast
 no shutdown
!
interface FastEthernet0/1
 description Vers API-SERVER
interface FastEthernet0/2
 description Vers ASA G1/3
!
end
write memory
```

---

## 6. Configuration Switch-Admin

```
enable
configure terminal
!
hostname Switch-Admin
!
line console 0
 password cisco
 login
line vty 0 4
 password cisco
 login
enable secret cisco123
!
interface range FastEthernet0/1 - 24
 switchport mode access
 switchport access vlan 1
 spanning-tree portfast
 no shutdown
!
interface FastEthernet0/1
 description Vers ADMIN-PC
interface FastEthernet0/2
 description Vers ASA G1/4
!
end
write memory
```

---

## 7. Configuration AccessPoint (`IoT_Network_Secure`)

**GUI (onglet Config → Port 1):**

| Paramètre | Valeur |
|---|---|
| Port Status | **On** (coché) |
| SSID | `IoT_Sensors` |
| 2.4 GHz Channel | 6 |
| Coverage Range | 140 |
| Authentication | **WPA2-PSK** |
| PSK Pass Phrase | `IoTSecure2024!` |
| Encryption Type | **AES** |

**Onglet Config → Port 0 (filaire):**
- Port Status: **On**
- Speed: Auto
- Duplex: Auto

---

## 8. Configuration API-SERVER (Server-PT)

**GUI: onglet Desktop → IP Configuration:**

| Paramètre | Valeur |
|---|---|
| IP Configuration | **Static** |
| IPv4 Address | `192.168.20.10` |
| Subnet Mask | `255.255.255.0` |
| Default Gateway | `192.168.20.1` |
| DNS Server | `8.8.8.8` |

**GUI: onglet Services → HTTP/HTTPS** (pour simuler l'API):
- HTTP: **On**
- HTTPS: **On**
- Tu peux laisser la page par défaut, l'important est que le port soit ouvert

---

## 9. Configuration ADMIN-PC (Laptop-PT)

**GUI: onglet Desktop → IP Configuration:**

| Paramètre | Valeur |
|---|---|
| IP Configuration | **Static** |
| IPv4 Address | `192.168.30.10` |
| Subnet Mask | `255.255.255.0` |
| Default Gateway | `192.168.30.1` |
| DNS Server | `192.168.20.10` |

---

## 10. Configuration des PIR (Motion Detector) — PIR-01 et PIR-02

**GUI: onglet Config → Wireless0:**

| Paramètre | Valeur |
|---|---|
| Authentication | **WPA2-PSK** |
| PSK Pass Phrase | `IoTSecure2024!` |
| Encryption Type | **AES** |
| IP Configuration | **DHCP** |

> Le SSID est défini globalement (le PIR rejoint automatiquement le réseau correspondant aux credentials).

Après l'application, fais **renew DHCP**: décoche puis recoche DHCP. L'IP doit passer de `<not set>` ou APIPA à `192.168.10.5x`.

---

## 11. Configuration des ESP32 (MCU-PT) — ESP1 et ESP2

**GUI: onglet Config → Wireless0:**

| Paramètre | Valeur |
|---|---|
| Authentication | **WPA2-PSK** |
| PSK Pass Phrase | `IoTSecure2024!` |
| Encryption Type | **AES** |
| IP Configuration | **DHCP** |

> Les ESP32 dans Packet Tracer (MCU-PT) ne supportent pas tout le code Arduino — on simulera la logique principale dans Packet Tracer (script Python intégré) et le **vrai code ESP32 sera sur Wokwi** en parallèle.

---

## 12. Ordre d'application (CRITIQUE)

Applique dans cet ordre, **sinon ça ne marche pas**:

1. **Câblage physique complet** (tableau section 2) — TOUS les câbles avant de toucher aux configs
2. **Switches** (sections 4, 5, 6) — pour avoir un L2 fonctionnel
3. **ASA** (section 3) — bloc entier
4. **AP** (section 7)
5. **API-SERVER + ADMIN-PC** (sections 8, 9) — IP statiques
6. **PIR + ESP** (sections 10, 11) — DHCP

---

## 13. Tests de validation

### Test 1 — DHCP IoT
Sur PIR-01 (terminal):
```
ipconfig
```
→ Doit afficher `IP: 192.168.10.50` (ou .51), GW `192.168.10.1`

### Test 2 — ADMIN-PC peut joindre l'API-SERVER
Sur ADMIN-PC (Command Prompt):
```
ping 192.168.20.10
```
→ Doit répondre

### Test 3 — Un PIR peut joindre l'API-SERVER (autorisé par ACL)
Sur PIR-01:
```
ping 192.168.20.10
```
→ Doit répondre (ICMP autorisé par l'ACL `IOT_IN`)

### Test 4 — Un PIR ne peut PAS joindre ADMIN-PC (bloqué par ACL)
Sur PIR-01:
```
ping 192.168.30.10
```
→ **Doit échouer** (ACL `IOT_IN` bloque tout sauf vers 192.168.20.10)

### Test 5 — Web client depuis PIR
Sur PIR-01 → Desktop → Web Browser → `http://192.168.20.10`
→ Doit afficher la page du serveur

---

## 14. Étape suivante après validation réseau

Une fois ces tests OK, on passe à:
- **Code ESP32 (Arduino C++) pour Wokwi** — connexion WiFi + lecture PIR + POST vers API
- **Serveur Flask Python** — API qui reçoit les alertes, authentification, dashboard web
- **Intégration**: les ESP32 simulés dans Wokwi envoient leurs alertes au serveur Flask qui tourne sur le PC du dev
