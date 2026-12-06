.pragma library

var DIFFICULTY_OPTIONS = ["!easy", "!med", "!hard", "!epic"];
var TIME_OPTIONS = ["~15m", "~30m", "~45m", "~1h", "~90m"];
var DEADLINE_OPTIONS = ["^today", "^tomorrow", "^fri", "^3d", "^1w"];

function categoryOptions(isFull) {
    return isFull
        ? ["@hetu", "@shilpa", "@chikitsa", "@vyavahara", "@adhyatma"]
        : ["@academics", "@work", "@health", "@personal", "@selfgrowth"];
}

function allCategoryOptions(isFull) {
    return isFull
        ? ["@hetu", "@shilpa", "@chikitsa", "@vyavahara", "@adhyatma", "@academics", "@work", "@health", "@personal", "@selfgrowth"]
        : ["@academics", "@work", "@health", "@personal", "@selfgrowth", "@hetu", "@shilpa", "@chikitsa", "@vyavahara", "@adhyatma"];
}

function analyzeInput(raw) {
    var trimmed = raw.trim();
    var tokens = trimmed.length > 0 ? trimmed.split(/\s+/) : [];
    var endsWithSpace = raw.length > 0 && /\s$/.test(raw);
    var activeToken = (!endsWithSpace && tokens.length > 0) ? tokens[tokens.length - 1] : "";
    var completedTokens = (!endsWithSpace && tokens.length > 0) ? tokens.slice(0, tokens.length - 1) : tokens;

    var hasCategory = false;
    var hasDifficulty = false;
    var hasTime = false;
    var hasDeadline = false;
    var hasSkill = false;
    var hasArc = false;
    var categoryId = 4;
    var difficulty = "med";

    function checkToken(tok, isCompleteWord) {
        var lower = tok.toLowerCase();
        if (lower.startsWith("@") && lower.length > 1) {
            var c = lower.slice(1);
            if (c === "academics" || c === "academic" || c === "hetu" ||
                c === "work" || c === "shilpa" ||
                c === "health" || c === "chikitsa" ||
                c === "personal" || c === "vyavahara" ||
                c === "self-growth" || c === "selfgrowth" || c === "growth" || c === "adhyatma" || isCompleteWord) {
                hasCategory = true;
                if (c === "academics" || c === "academic" || c === "hetu") categoryId = 1;
                else if (c === "work" || c === "shilpa") categoryId = 2;
                else if (c === "health" || c === "chikitsa") categoryId = 3;
                else if (c === "personal" || c === "vyavahara") categoryId = 4;
                else if (c === "self-growth" || c === "selfgrowth" || c === "growth" || c === "adhyatma") categoryId = 5;
            }
        } else if (lower.startsWith("!") && lower.length > 1) {
            var d = lower.slice(1);
            if (d === "easy" || d === "med" || d === "medium" || d === "hard" || d === "epic" || isCompleteWord) {
                hasDifficulty = true;
                if (d === "easy") difficulty = "easy";
                else if (d === "med" || d === "medium") difficulty = "med";
                else if (d === "hard") difficulty = "hard";
                else if (d === "epic") difficulty = "epic";
            }
        } else if (lower.startsWith("~") && lower.length > 1) {
            var t = lower.slice(1);
            if (/^\d+(\.\d+)?[mh]$/.test(t) || (isCompleteWord && /^\d+$/.test(t))) {
                hasTime = true;
            }
        } else if (lower.startsWith("^") && lower.length > 1) {
            var dl = lower.slice(1);
            if (dl === "today" || dl === "tod" || dl === "tomorrow" || dl === "tmrw" || dl === "tom" ||
                dl === "mon" || dl === "tue" || dl === "wed" || dl === "thu" || dl === "fri" || dl === "sat" || dl === "sun" ||
                /^\d+[dw]$/.test(dl) || /^\d{4}-\d{2}-\d{2}$/.test(dl) || isCompleteWord) {
                hasDeadline = true;
            }
        } else if (lower.startsWith("#") && lower.length > 1) {
            hasSkill = true;
        } else if (lower.startsWith("&") && lower.length > 1) {
            hasArc = true;
        }
    }

    for (var i = 0; i < completedTokens.length; ++i) {
        checkToken(completedTokens[i], true);
    }
    if (activeToken.length > 0) {
        checkToken(activeToken, false);
    }

    return {
        endsWithSpace: endsWithSpace,
        activeToken: activeToken,
        hasCategory: hasCategory,
        hasDifficulty: hasDifficulty,
        hasTime: hasTime,
        hasDeadline: hasDeadline,
        hasSkill: hasSkill,
        hasArc: hasArc,
        categoryId: categoryId,
        difficulty: difficulty
    };
}

function firstMatch(prefix, options, fallback) {
    var lower = prefix.toLowerCase();
    for (var i = 0; i < options.length; ++i) {
        if (options[i].startsWith(lower)) {
            return options[i];
        }
    }
    return fallback;
}

function matchingOptions(prefix, options) {
    var lower = prefix.toLowerCase();
    var out = [];
    for (var i = 0; i < options.length; ++i) {
        if (options[i].startsWith(lower)) {
            out.push(options[i]);
        }
    }
    return out;
}

function computeGhostText(raw, backend, isFull, emptyPlaceholder) {
    if (raw.length === 0) {
        return emptyPlaceholder || "Quest title...";
    }

    var state = analyzeInput(raw);
    var active = state.activeToken;
    var lower = active.toLowerCase();
    var sep = state.endsWithSpace ? "" : " ";
    var allCats = allCategoryOptions(isFull);
    var cats = categoryOptions(isFull);

    if (lower.startsWith("@") && !state.hasCategory) {
        var catMatches = matchingOptions(lower, allCats);
        if (catMatches.length > 0) {
            var cPrimary = catMatches[0].slice(lower.length);
            var cOthers = catMatches.slice(1).join(" ");
            return cOthers.length > 0 ? (cPrimary + "  (" + cOthers + ")") : cPrimary;
        }
        return "";
    }

    if (lower.startsWith("!") && !state.hasDifficulty) {
        var diffMatches = matchingOptions(lower, DIFFICULTY_OPTIONS);
        if (diffMatches.length > 0) {
            var dPrimary = diffMatches[0].slice(lower.length);
            var dOthers = diffMatches.slice(1).join(" ");
            return dOthers.length > 0 ? (dPrimary + "  (" + dOthers + ")") : dPrimary;
        }
        return "";
    }

    if (lower.startsWith("~") && !state.hasTime) {
        var timeMatches = matchingOptions(lower, TIME_OPTIONS);
        if (timeMatches.length > 0) {
            var tPrimary = timeMatches[0].slice(lower.length);
            var tOthers = timeMatches.slice(1).join(" ");
            return tOthers.length > 0 ? (tPrimary + "  (" + tOthers + ")") : tPrimary;
        }
        if (/^~\d+$/.test(lower)) {
            return "m";
        }
        return "";
    }

    if (lower.startsWith("^") && !state.hasDeadline) {
        var dlMatches = matchingOptions(lower, DEADLINE_OPTIONS);
        if (dlMatches.length > 0) {
            var dlPrimary = dlMatches[0].slice(lower.length);
            var dlOthers = dlMatches.slice(1).join(" ");
            return dlOthers.length > 0 ? (dlPrimary + "  (" + dlOthers + ")") : dlPrimary;
        }
        if (/^\^\d+$/.test(lower)) {
            return "d";
        }
        return "";
    }

    if (lower.startsWith("#")) {
        if (lower === "#") {
            return "skill";
        }
        for (var i = 0; i < backend.skills.length; ++i) {
            var candidate = "#" + backend.skills[i].name.toLowerCase();
            if (candidate.startsWith(lower) && candidate.length > lower.length) {
                return candidate.slice(lower.length);
            }
        }
    }

    if (lower.startsWith("&")) {
        if (lower === "&") {
            if (backend.questArcs.length > 0) {
                return backend.questArcs[0].title.replace(/\s+/g, "-");
            }
            return "main-arc";
        }
        for (var j = 0; j < backend.questArcs.length; ++j) {
            var slug = "&" + backend.questArcs[j].title.replace(/\s+/g, "-");
            if (slug.toLowerCase().startsWith(lower) && slug.length > lower.length) {
                return slug.slice(lower.length);
            }
        }
        return "";
    }

    if (!state.hasCategory) {
        return sep + cats.join(" | ");
    }
    if (!state.hasDifficulty) {
        return sep + "!easy | !med | !hard | !epic";
    }
    if (!state.hasTime) {
        var suggested = backend.suggestedMinutesFor(state.categoryId, state.difficulty);
        if (suggested > 0) {
            return sep + "~" + suggested + "m (suggested) | ~15m | ~30m | ~45m | ~1h";
        }
        return sep + "~15m | ~30m | ~45m | ~1h | ~90m";
    }
    if (!state.hasDeadline) {
        return sep + "^today | ^tomorrow | ^fri | ^3d | #skill | &arc";
    }
    if (!state.hasSkill) {
        return sep + "#skill | &arc";
    }
    if (!state.hasArc) {
        return sep + "&arc";
    }
    return "";
}

function applyTabCompletion(raw, backend, isFull) {
    if (raw.trim().length === 0) {
        return raw;
    }

    var state = analyzeInput(raw);
    var active = state.activeToken;
    var lower = active.toLowerCase();
    var allCats = allCategoryOptions(isFull);
    var cats = categoryOptions(isFull);

    function replaceActiveToken(replacement) {
        var prefixLen = raw.length - active.length;
        return raw.slice(0, prefixLen) + replacement;
    }

    function cycleOrComplete(options) {
        var idx = options.indexOf(lower);
        if (idx !== -1) {
            return replaceActiveToken(options[(idx + 1) % options.length]);
        }
        return replaceActiveToken(firstMatch(lower, options, options[0]));
    }

    if (lower.startsWith("@")) {
        return cycleOrComplete(allCats);
    }
    if (lower.startsWith("!")) {
        return cycleOrComplete(DIFFICULTY_OPTIONS);
    }
    if (lower.startsWith("~")) {
        return cycleOrComplete(TIME_OPTIONS);
    }
    if (lower.startsWith("^")) {
        return cycleOrComplete(DEADLINE_OPTIONS);
    }
    if (lower.startsWith("#")) {
        if (lower === "#") {
            return replaceActiveToken("#skill");
        }
        for (var i = 0; i < backend.skills.length; ++i) {
            var candidate = "#" + backend.skills[i].name.toLowerCase();
            if (candidate.startsWith(lower)) {
                return replaceActiveToken(candidate);
            }
        }
        return raw;
    }
    if (lower.startsWith("&")) {
        if (backend.questArcs.length > 0) {
            for (var j = 0; j < backend.questArcs.length; ++j) {
                var slug = "&" + backend.questArcs[j].title.replace(/\s+/g, "-");
                if (slug.toLowerCase().startsWith(lower)) {
                    return replaceActiveToken(slug);
                }
            }
        }
        if (lower === "&") {
            return replaceActiveToken("&main-arc");
        }
        return raw;
    }

    var sep = state.endsWithSpace ? "" : " ";
    if (!state.hasCategory) {
        return raw + sep + cats[0];
    }
    if (!state.hasDifficulty) {
        return raw + sep + "!med";
    }
    if (!state.hasTime) {
        var suggested = backend.suggestedMinutesFor(state.categoryId, state.difficulty);
        return raw + sep + (suggested > 0 ? ("~" + suggested + "m") : "~30m");
    }
    if (!state.hasDeadline) {
        return raw + sep + "^today";
    }
    if (!state.hasSkill) {
        return raw + sep + "#skill";
    }
    if (!state.hasArc) {
        var defaultArc = backend.questArcs.length > 0
            ? ("&" + backend.questArcs[0].title.replace(/\s+/g, "-"))
            : "&main-arc";
        return raw + sep + defaultArc;
    }
    return raw;
}
