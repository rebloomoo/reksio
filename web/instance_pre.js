// the engine's script in a scope of its own, so that it can run again for a new instance (a game's exit:
// index.html's newInstance), with what the page reads of it handed out at the end (instance_post.js)
(function () {
var Module = self.Module;
