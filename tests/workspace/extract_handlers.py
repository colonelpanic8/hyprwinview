"""Compile the real input and transition handlers against the compositor doubles in handlers.cpp."""

from pathlib import Path
import sys

src = Path(__file__).resolve().parents[2] / "src"
out = Path(sys.argv[1])


def definition(path, signature):
    source = (src / path).read_text()
    start = source.index(signature)
    opening = source.index("{", start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


(out / "swipe.inc").write_text(
    definition("workspace/manager.hpp", "struct Swipe {") + " swipe;\n"
)
handlers = {
    "workspace/module.cpp": [
        "bool handleWorkspaceKeyPress(",
        "bool handleWorkspaceButtonPress(",
        "void releaseWorkspaceButton(",
        "static void on_swipe_end(",
    ],
    "overview/input.cpp": [
        "SP<IKeyboard> keyboardForKeyEvent(",
        "void handleOverviewKey(",
        "void handleOverviewButton(",
        "void resetOverviewInput(",
    ],
    "workspace/manager.cpp": [
        "bool HTManager::has_active_view(",
        "void HTManager::dismiss_all(",
    ],
    "workspace/overview.cpp": [
        "void HTView::dismiss(",
        "void HTView::show(",
        "void HTView::hide(",
    ],
    "workspace/input.cpp": [
        "bool HTManager::press_button(",
        "void HTManager::release_button(",
        "bool HTManager::on_mouse_move(",
        "bool HTManager::exit_to_workspace(",
        "bool HTManager::on_key_press(",
        "void HTManager::swipe_start(",
        "bool HTManager::swipe_update(",
        "void HTManager::swipe_end(",
    ],
}
(out / "handlers.inc").write_text(
    "\n".join(
        definition(path, signature)
        for path, signatures in handlers.items()
        for signature in signatures
    )
    + "\n"
)
