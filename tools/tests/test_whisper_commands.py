"""core-ui claims the whisper, reply and global chat commands (#3567, #3597). D2R matches a command by its localized CommandName and its
aliases, and its own command wins silently. Its "Reply" also rewrites the input to "/w <last whisperer>" while typing."""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
COMMANDS = ROOT / "files" / "data" / "global" / "commands"
# Every ASCII name and alias of D2R 95032's other command files, in all its languages.
NATIVE = set("""aus ausente away nieobecny c canal channel d2notify d2powiadomienia notificacionesd2 aterrorizado aterrorizados
groza terrorisiert terrorized terrorizzante tz dnd nm ocupado amigos f friends znajomi ajuda ayuda help pomoc ignorar ignore
ignoruj squelch ignorarprivado ignoreprivate ignorujprywatne ignorarpublico ignorepublic ignorujpubliczne ignorarsussurro
ignorarsusurros ignorewhisper ladder ranking tournoi mensagem mensaje message msg local offline enlinea online o opcion opcja
option disponibilidad disponibilidade setavailability ustawstatus czas hora time uberdiablo anulujignoro darvoz permitir
unignore unsquelch noignorarprivado permitirprivado unignoreprivate noignorarpublico permitirpublico unignorepublic
noignorarsusurros permitirsussurro unignorewhisper kto quem quien who kimjestem quemsoueu quiensoy whoami kimjest quienes
whois""".split())


class WhisperCommands(unittest.TestCase):
    def test_the_game_leaves_the_names_to_the_plugin(self):
        source = (ROOT / "plugin" / "core-ui" / "whisper" / "whisper_link.h").read_text(encoding="utf-8")
        claimed = set(re.findall(r'\{"(\w+)", Verb::\w+\}', source))
        self.assertLessEqual({"w", "pm", "whisper", "r", "reply", "g", "global", "countdown", "block", "unblock"}, claimed)
        self.assertFalse(claimed & NATIVE)
        for name in ("whisper", "reply"):
            data = json.loads((COMMANDS / f"{name}.json").read_text(encoding="utf-8"))
            # The description's text as the name: a sentence, so nobody types it as a command.
            self.assertEqual(data["CommandName"], data["Description"])
            self.assertFalse(claimed & set(data["Aliases"]))
            self.assertFalse([a for a in data["Aliases"] if a.isascii()])
            self.assertNotEqual(data["Execute"], "Reply")

    def test_the_banner_starts_hidden_and_takes_no_input(self):
        source = (ROOT / "plugin" / "core-ui" / "whisper" / "whisper.cpp").read_text(encoding="utf-8")
        layout = json.loads((ROOT / "files/data/global/ui/layouts/hudmessagepanelhd.json").read_text(encoding="utf-8"))
        banner, = [c for c in layout["children"] if c["name"] == "PD2RBanner"]
        self.assertIs(banner["fields"]["visible"], False)
        self.assertLessEqual({c["type"] for c in banner["children"]}, {"RectangleWidget", "TextBoxWidget"})
        for name in (layout["name"], banner["name"], *(c["name"] for c in banner["children"] if c["type"] == "TextBoxWidget")):
            self.assertIn(f'"{name}"', source)


if __name__ == "__main__":
    unittest.main()
