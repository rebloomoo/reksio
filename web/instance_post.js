self.FS = FS;
// the launcher's menu of a game reads that game's saves from their store (web/tilemenu.js)
self.IDBFS = typeof IDBFS !== 'undefined' ? IDBFS : undefined;
self.ENV = Module.ENV;
self.PThread = typeof PThread !== 'undefined' ? PThread : undefined;
self.JSEvents = typeof JSEvents !== 'undefined' ? JSEvents : undefined;
if (Module) Module.memoryNow = function () { return wasmMemory; };
})();
