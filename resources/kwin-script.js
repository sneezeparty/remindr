// Remindr helper script for KWin (generated and loaded by Remindr over D-Bus; safe to delete).
//
// Privacy: this script only ever looks at a window's app ID (desktopFileName / resourceClass).
// It never reads window titles (captions), contents, or input, and it only sends those app IDs
// to Remindr's own D-Bus service on the local session bus.
(function () {
    "use strict";
    const SELF = "local.remindr.tasks";
    const SVC = SELF, PATH = "/Remindr", IFACE = SELF;
    const MODE = "@MODE@";          // "all" | "chosen" | "never"
    const EXCLUDE = @EXCLUDE@;      // hide Remindr's windows from screenshots / screen casts
    const RESTORE = @RESTORE@;      // restore Remindr's saved position when its window appears

    let lastOther = null;           // {rc, dfn} of the last active window that isn't Remindr
    let seq = 0;

    function isSelf(w) { return !!w && (w.desktopFileName === SELF || w.resourceClass === SELF); }
    function isMain(w) { return isSelf(w) && w.normalWindow && !w.transient; }
    function mains() { return workspace.windowList().filter(isMain); }
    function setAbove(on) {
        mains().forEach(function (w) { if (w.keepAbove !== on) w.keepAbove = on; });
    }

    function evaluate() {
        if (MODE === "all") { setAbove(true); return; }
        if (MODE === "never") { setAbove(false); return; }
        const a = workspace.activeWindow;
        if (a && !isSelf(a))
            lastOther = { rc: a.resourceClass || "", dfn: a.desktopFileName || "" };
        if (!lastOther) { setAbove(false); return; }
        const mySeq = ++seq;
        callDBus(SVC, PATH, IFACE, "ShouldFloat", lastOther.rc, lastOther.dfn, function (r) {
            if (mySeq === seq) setAbove(!!r);
        });
    }

    function setupSelf(w) {
        if (!isSelf(w)) return;
        if ("excludeFromCapture" in w) w.excludeFromCapture = EXCLUDE;
        if (!isMain(w)) return;
        if (RESTORE) {
            callDBus(SVC, PATH, IFACE, "SavedPosition", function (pos) {
                if (!pos) return;
                const p = String(pos).split(",").map(Number);
                if (p.length !== 2 || isNaN(p[0]) || isNaN(p[1])) return;
                restore(w, p[0], p[1]);
            });
        }
        w.interactiveMoveResizeFinished.connect(function () { report(w); });
    }

    // The first configure handshake can land after our move and put the window back where KWin first
    // placed it. For a short while after the window appears, re-apply the saved position if that happens
    // (never during a user move/resize, at most a few times).
    function restore(w, x, y) {
        const until = Date.now() + 1500;
        let tries = 0;
        function apply() {
            const g = w.frameGeometry;
            if (g.x !== x || g.y !== y)
                w.frameGeometry = { x: x, y: y, width: g.width, height: g.height };
        }
        function onChange() {
            if (Date.now() > until || w.move || w.resize || ++tries > 6) {
                w.frameGeometryChanged.disconnect(onChange);
                return;
            }
            apply();
        }
        w.frameGeometryChanged.connect(onChange);
        w.interactiveMoveResizeStarted.connect(function () { tries = 99; });
        apply();
    }

    function report(w) {
        const g = w.frameGeometry;
        callDBus(SVC, PATH, IFACE, "ReportGeometry", g.x, g.y, g.width, g.height);
    }

    function reportApps() {
        const seen = {};
        const out = [];
        workspace.windowList().forEach(function (w) {
            if (!w.normalWindow || isSelf(w) || w.skipTaskbar) return;
            const key = (w.desktopFileName || "") + "|" + (w.resourceClass || "");
            if (key === "|" || seen[key]) return;
            seen[key] = true;
            out.push(key);
        });
        callDBus(SVC, PATH, IFACE, "ReportRunningApps", out.join("\n"));
    }

    workspace.windowList().forEach(setupSelf);
    workspace.windowAdded.connect(function (w) {
        setupSelf(w);
        if (isMain(w)) evaluate();
    });
    workspace.windowActivated.connect(evaluate);
    evaluate();
    reportApps();
})();
