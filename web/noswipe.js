// no browser back / forward by a swipe: a sideways two finger scroll on a trackpad is cancelled, and
// what gets through on ios (safari's edge swipe) comes back through a history entry of our own. a
// touch is never cancelled where it starts: that would take the click from whatever is at the screen's
// edge, the game's buttons and the save box included. the page's touchmove handler and its css
// (overscroll-behavior:none, touch-action:none) do the rest
(function (root, factory) {
  if (typeof module !== 'undefined' && module.exports) module.exports = factory;
  else factory(root, document, history);
})(this, function (win, doc, hist) {
  win.addEventListener('wheel', function (e) {
    if (Math.abs(e.deltaX) > Math.abs(e.deltaY)) e.preventDefault();
  }, { passive: false, capture: true });
  var guarded = false;
  function guard() {
    if (guarded) return;
    guarded = true;
    try { hist.pushState({ noswipe: 1 }, '', win.location.href); } catch (err) {}
  }
  // browsers skip an entry added before the user touched the page, so again at the first touch
  guard();
  function first() { guarded = false; guard(); doc.removeEventListener('pointerdown', first, true); }
  doc.addEventListener('pointerdown', first, true);
  win.addEventListener('popstate', function () {
    guarded = false;
    guard();
  });
});
