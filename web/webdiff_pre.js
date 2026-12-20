// tools/webdiff.sh's build for node (BLOOMOO_WEB_NODE): what the page gives the engine. the
// BLOOMOO_ variables reach getenv, before the static constructors read them, and a browser frame
// is a turn of node's loop
globalThis.requestAnimationFrame = function (f) { setImmediate(f); };
// waitForBrowserFrame (app_main.cpp) asks whether the page is hidden and listens for it to come back: here a
// page that is always shown
if (typeof document === 'undefined')
  globalThis.document = { hidden: false, addEventListener: function () {}, removeEventListener: function () {} };
Module['preRun'] = [function () {
  for (var k in process.env)
    if (k.indexOf('BLOOMOO_') === 0) ENV[k] = process.env[k];
}];
