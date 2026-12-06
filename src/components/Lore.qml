pragma Singleton
import QtQuick

QtObject {
    id: root

    readonly property var data: backend.loreData || ({})
    readonly property bool isFull: backend.loreLevel !== "light"

    function t(key) {
        void backend.loreLevel;
        const terms = data.terms || {};
        const entry = terms[key];
        if (!entry) return key;
        return isFull ? (entry.full || entry.light || key) : (entry.light || entry.full || key);
    }

    function rankTitle(letter) {
        const ranks = data.ranks || {};
        const entry = ranks[letter];
        return entry ? entry.title : letter;
    }

    function categoryToken(plainName) {
        void backend.loreLevel;
        const cats = data.categories || {};
        const entry = cats[plainName];
        if (!entry) return (plainName || "personal").toLowerCase();
        return isFull ? entry.full : entry.light;
    }

    function attrName(plainName) {
        void backend.loreLevel;
        const attrs = data.attributes || {};
        const entry = attrs[plainName];
        if (!entry) return plainName;
        return isFull ? entry.full : entry.light;
    }

    readonly property var glossaryGroups: data.glossary || []
}
