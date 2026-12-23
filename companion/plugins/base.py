from abc import ABC, abstractmethod
from typing import Any, Optional


class Plugin(ABC):
    """Base class for expandable Mac companion plugins."""

    name: str = "base"

    @abstractmethod
    def collect(self) -> dict[str, Any]:
        """Return state payload slice for this plugin."""

    def handle_action(self, cmd: str, item_id: str = "") -> Optional[dict[str, str]]:
        """Handle an action from the CYD. Optionally return a toast dict."""
        return None
