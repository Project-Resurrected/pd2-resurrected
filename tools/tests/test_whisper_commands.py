"""core-ui claims the whisper and reply commands (#3567). D2R matches a command by its localized CommandName and its
aliases, and its own command wins silently. Its "Reply" also rewrites the input to "/w <last whisperer>" while typing."""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
COMMANDS = ROOT / "files" / "data" / "global" / "commands"


class WhisperCommands(unittest.TestCase):
    def test_the_game_leaves_the_names_to_the_plugin(self):
        source = (ROOT / "plugin" / "core-ui" / "whisper" / "whisper.cpp").read_text(encoding="utf-8")
        claimed = set(re.findall(r'\{"(\w+)", (?:nullptr|&reply)\}', source))
        self.assertLessEqual({"w", "pm", "whisper", "r", "reply"}, claimed)
        for name in ("whisper", "reply"):
            data = json.loads((COMMANDS / f"{name}.json").read_text(encoding="utf-8"))
            # The description's text as the name: a sentence, so nobody types it as a command.
            self.assertEqual(data["CommandName"], data["Description"])
            self.assertFalse(claimed & set(data["Aliases"]))
            self.assertFalse([a for a in data["Aliases"] if a.isascii()])
            self.assertNotEqual(data["Execute"], "Reply")


if __name__ == "__main__":
    unittest.main()
