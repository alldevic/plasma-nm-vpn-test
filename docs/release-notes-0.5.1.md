# Release notes for 0.5.1

The text of the 0.5.1 release on GitHub, English first, then Russian.

---

A fix for applications that go directly.

**What changes for you**
- **Chromium in a list that goes directly** no longer sends other browsers around the VPN. In 0.5.0, a direct list with Chromium also matched the scope Chromium's browser process moves into, `org.chromium.Chromium`, which Opera, Brave, Microsoft Edge and Yandex Browser use too: those browsers went directly, in part or almost whole, though only Chromium was listed. Now Chromium goes directly by the unit Plasma starts it in, as in 0.4.0, and the others follow the mode. In a list that goes through the VPN nothing changes: there that name can only send more through the VPN.
- Found while checking the vendors' browsers for 0.6.0. If you list Chromium as direct and use one of those browsers, restart them after upgrading.
- **Not followed through the VPN in 0.5.x**, found by the same check: Telegram (every build: Plasma starts it through D-Bus, where its traffic cannot be told apart), Signal and Opera. Listed through the VPN, they follow the connection's mode. Use “All traffic through the VPN” for them; 0.6.0 is planned to follow Signal and Opera. The README's how-to says how to check a messenger itself.

**Upgrading:** `sudo apt update && sudo apt upgrade`. Connections may stay up; reconnect those with applications in their lists.

| Package | Core |
|---|---|
| `plasma-nm-vpn-sb` | sing-box 1.14.8 |
| `plasma-nm-vpn-xray` | Xray 26.11.9 |
| `plasma-nm-vpn-amneziawg` | amneziawg-go v3.1.20261116, awg from amneziawg-tools v3.1.20260812 |

**Licenses:** as in 0.5.0. sing-box's sources with the Go dependencies are `sing-box-1.14.8-source.tar.xz` below.

Every `.deb` has a build provenance attestation: `gh attestation verify <file> --repo alldevic/plasma-nm-vpn`.

---

Исправление для приложений, которые идут напрямую.

**Что меняется для вас**
- **Chromium в списке «напрямую»** больше не отправляет мимо VPN другие браузеры. В 0.5.0 список «напрямую» с Chromium совпадал и с юнитом, в который переходит процесс браузера Chromium, `org.chromium.Chromium`, а туда же переходят Opera, Brave, Microsoft Edge и Яндекс Браузер: эти браузеры шли напрямую частично или почти целиком, хотя в списке был только Chromium. Теперь Chromium идёт напрямую по юниту, в котором его запускает Plasma, как в 0.4.0, а остальные — по режиму. В списке «через VPN» ничего не меняется: там это имя может отправить через VPN только больше.
- Найдено при проверке браузеров производителей для 0.6.0. Если у вас Chromium в списке «напрямую» и вы пользуетесь одним из этих браузеров, перезапустите их после обновления.
- **В 0.5.x через VPN не отслеживаются**, найдено той же проверкой: Telegram (все сборки: Plasma запускает его через D-Bus, где его трафик не отличить), Signal и Opera. В списке «через VPN» они идут по режиму подключения. Для них выберите «Весь трафик через VPN»; в 0.6.0 запланировано отслеживать Signal и Opera. Как проверить сам мессенджер, — в инструкции README.

**Обновление:** `sudo apt update && sudo apt upgrade`. Подключения могут оставаться поднятыми; переподключите те, у которых в списках есть приложения.

| Пакет | Ядро |
|---|---|
| `plasma-nm-vpn-sb` | sing-box 1.14.8 |
| `plasma-nm-vpn-xray` | Xray 26.11.9 |
| `plasma-nm-vpn-amneziawg` | amneziawg-go v3.1.20261116, awg из amneziawg-tools v3.1.20260812 |

**Лицензии:** как в 0.5.0. Исходники sing-box вместе с зависимостями Go — `sing-box-1.14.8-source.tar.xz` ниже.

У каждого `.deb` есть аттестация происхождения сборки: `gh attestation verify <file> --repo alldevic/plasma-nm-vpn`.
