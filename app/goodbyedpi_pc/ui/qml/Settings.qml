import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "."

Scroller {
    id: root
    required property var app
    signal open(string page)
    readonly property var t: app.t
    readonly property var v: app.values
    readonly property bool custom: v.bypass_mode === "custom"
    readonly property var mode: app.modes.find(m => m.value === v.bypass_mode)
    readonly property var dns: app.dnsServers.find(s => s.value === v.dns_server)

    component Switch: Row {
        property string key
        toggle: true
        title: root.t["pref_" + key]
        on: root.v[key]
        onSwitched: on => root.app.setValue(key, on)
    }

    Section { text: root.t.pref_connection; Layout.topMargin: 4 }
    Row { title: root.t.pref_bypass_mode + ": " + root.mode.text; detail: root.mode.detail; arrow: true; onClicked: modeChoice.open() }
    Switch { key: "encrypted_dns"; detail: root.t.pref_encrypted_dns_summary }
    Row { title: root.t.pref_dns; detail: root.t.pref_dns_summary_format.replace("{0}", root.dns.text).replace("{1}", root.dns.detail); arrow: true; onClicked: dnsChoice.open() }
    Row { title: root.t.pref_excluded_apps; detail: root.v.excluded_apps.length ? root.v.excluded_apps.join(", ") : root.t.pref_excluded_apps_summary; arrow: true; onClicked: root.open("apps") }
    Row { visible: root.app.canAutostart; title: root.t.pref_autostart; detail: root.t.pref_autostart_summary; toggle: true; on: root.app.autostart; onSwitched: on => root.app.setAutostart(on) }
    Switch { key: "ipv6"; detail: root.t.pref_ipv6_summary }

    Section { text: root.t.pref_updates }
    Row { title: root.t.pref_updates_open; detail: "v" + root.app.version + " · " + (root.app.update.tag ? root.t.update_available_format.replace("{0}", root.app.update.tag) : root.t.status_up_to_date); arrow: true; onClicked: root.open("updates") }
    Switch { key: "auto_update_check"; title: root.t.pref_auto_update; detail: root.t.pref_auto_update_summary }
    Switch { key: "auto_download"; detail: root.t.pref_auto_download_summary }
    Switch { key: "announcements"; title: root.t.pref_news; detail: root.t.pref_news_summary }
    Switch { key: "include_prereleases"; title: root.t.pref_prereleases; detail: root.t.pref_prereleases_summary }

    Section { text: root.t.pref_advanced }
    Row { title: root.t.pref_diagnostics; detail: root.t.pref_diagnostics_summary; arrow: true; onClicked: { report.text = root.app.report(); report.open() } }
    Row { title: root.t.pref_engine_info; detail: root.app.setup; hoverEnabled: false; activeFocusOnTab: false }
    Switch { visible: root.custom; key: "host_split"; detail: root.t.pref_host_split_summary }
    Switch { visible: root.custom; key: "tlsrec"; detail: root.t.pref_tlsrec_summary }
    Switch { visible: root.custom; key: "disorder"; detail: root.t.pref_disorder_summary }
    Row { visible: root.custom; title: root.t.pref_split_pos; picked: root.v.split_pos; arrow: true; onClicked: number.ask("split_pos", title) }
    Switch { visible: root.custom; key: "fake_on" }
    Row { visible: root.custom; title: root.t.pref_fake_ttl; picked: root.v.fake_ttl; arrow: true; onClicked: number.ask("fake_ttl", title) }

    Section { text: root.t.pref_about }
    Row { title: root.t.pref_language; picked: root.app.languages.find(l => l.value === root.app.language).text; arrow: true; onClicked: languageChoice.open() }
    Row { title: root.t.pref_legal; detail: root.t.pref_legal_summary; arrow: true; onClicked: root.open("legal") }
    Row { title: root.t.pref_developer; detail: "@srxnvseid"; onClicked: root.app.openLink("github") }
    Row { title: "GitHub"; detail: "github.com/srxnvseid"; onClicked: root.app.openLink("github") }
    Row { title: "LinkedIn"; detail: "linkedin.com/in/srxnvseid"; onClicked: root.app.openLink("linkedin") }
    Row { title: root.t.pref_source; detail: "github.com/srxnvseid/goodbyedpi-pc"; onClicked: root.app.openLink("source") }
    Row { title: root.t.pref_credits; detail: root.t.pref_credits_summary; onClicked: root.app.openLink("credits") }
    Row { title: root.t.pref_version; detail: "v" + root.app.version; onClicked: root.open("updates") }

    Choice { id: modeChoice; title: root.t.pref_bypass_mode; options: root.app.modes; current: root.v.bypass_mode; onChosen: value => root.app.setValue("bypass_mode", value) }
    Choice { id: dnsChoice; title: root.t.pref_dns; options: root.app.dnsServers; current: root.v.dns_server; onChosen: value => root.app.setValue("dns_server", value) }
    Choice { id: languageChoice; title: root.t.pref_language; options: root.app.languages; current: root.app.language; onChosen: value => root.app.setLanguage(value) }

    Sheet {
        id: number
        property string key
        function ask(what, name) { key = what; title = name; field.text = root.v[what]; open(); field.selectAll(); field.forceActiveFocus() }
        function save() { if (field.acceptableInput) { root.app.setValue(key, parseInt(field.text)); close() } }
        TextField {
            id: field
            Layout.fillWidth: true
            implicitHeight: 40
            leftPadding: 14
            color: Theme.text
            font.pixelSize: 16
            validator: IntValidator { bottom: 1; top: 64 }
            inputMethodHints: Qt.ImhDigitsOnly
            background: Rectangle { radius: 10; color: Theme.raised }
            Accessible.name: number.title
            onAccepted: number.save()
        }
        Words { text: "1–64"; font.pixelSize: 12; color: Theme.muted }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: 8
            Pill { quiet: true; text: root.t.cancel; onClicked: number.close() }
            Pill { primary: true; text: "OK"; enabled: field.acceptableInput; onClicked: number.save() }
        }
    }

    Sheet {
        id: report
        property alias text: lines.text
        title: root.t.pref_diagnostics
        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            implicitHeight: lines.implicitHeight
            contentHeight: lines.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            TextEdit { id: lines; width: parent.width; readOnly: true; selectByMouse: true; wrapMode: TextEdit.Wrap; color: Theme.secondary; selectionColor: Theme.hover; font.family: "Cascadia Mono"; font.pixelSize: 11 }
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: 8
            Pill { quiet: true; text: root.t.close; onClicked: report.close() }
            Pill { primary: true; text: root.t.copy; onClicked: { root.app.copy(report.text); report.close() } }
        }
    }
}
