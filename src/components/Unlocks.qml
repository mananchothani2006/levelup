pragma Singleton
import QtQuick

QtObject {
    id: root

    function has(key) {
        void backend.unlockedKeys;
        void backend.sandboxMode;
        return backend.hasUnlock(key);
    }
}
