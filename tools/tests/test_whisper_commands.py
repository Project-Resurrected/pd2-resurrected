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

    def test_the_toast_is_one_small_hidden_line(self):
        source = (ROOT / "plugin" / "core-ui" / "whisper" / "whisper.cpp").read_text(encoding="utf-8")
        layout = json.loads((ROOT / "files/data/global/ui/layouts/hudlevelnameshd.json").read_text(encoding="utf-8"))
        self.assertIn(f'"{layout["name"]}"', source)
        self.assertEqual(["NameText", "DesecratedText"], [c["name"] for c in layout["children"][:2]])  # the game's own
        for box in layout["children"][2:]:
            fields = box["fields"]
            self.assertIn(f'"{box["name"]}"', source)
            self.assertEqual("TextBoxWidget", box["type"])  # takes no input
            self.assertIs(fields["visible"], False)
            self.assertIs(fields["truncateWithEllipsis"], True)
            self.assertNotIn("options", fields["style"])  # no line wrap
            self.assertLessEqual(fields["rect"]["width"], 3840 / 3)
            self.assertEqual(-fields["rect"]["width"] / 2, fields["rect"]["x"])


if __name__ == "__main__":
    unittest.main()
