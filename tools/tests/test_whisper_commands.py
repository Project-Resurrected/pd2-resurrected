"""core-ui claims /w and /r (#3567): D2R's own aliases for them would win silently and send a whisper as game chat."""
import json
import unittest
from pathlib import Path

COMMANDS = Path(__file__).resolve().parents[2] / "files" / "data" / "global" / "commands"


class WhisperCommands(unittest.TestCase):
    def test_only_the_long_names_stay_native(self):
        for name, command in (("whisper", "D2CommandsWhisper"), ("reply", "D2CommandsReply")):
            data = json.loads((COMMANDS / f"{name}.json").read_text(encoding="utf-8"))
            self.assertEqual((data["CommandName"], data["Aliases"]), (command, [name]))


if __name__ == "__main__":
    unittest.main()
