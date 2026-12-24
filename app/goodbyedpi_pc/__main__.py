"""Starts the app. --hidden: only next to the clock, with protection on (used by "Start with Windows").
--quit: ends the running app (used by the installer)."""

import sys


def main() -> int:
    from goodbyedpi_pc.ui.app import leave, run

    if "--quit" in sys.argv[1:]:
        return leave()
    return run(hidden="--hidden" in sys.argv[1:])


if __name__ == "__main__":
    sys.exit(main())
