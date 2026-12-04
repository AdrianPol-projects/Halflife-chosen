// Half-Life in the browser (Xash3D FWGS, the Chosen web launcher). build-web.sh appends the engine's
// libraries and the game code (WebAssembly side modules) to extra.
window.CHOSEN_GAME = {
    id: 'halflife',
    title: 'Half-Life',
    module: './xash.js',
    // your files: read-only under /rodir; saves and settings in /valve (kept in the browser)
    root: '/rodir',
    saves: '/valve',
    dataFolders: ['valve'],
    folder: function (name) { return /\.(wad|pak)$/i.test(name) ? 'valve/' : ''; },
    needed: [{ test: /^valve\/(halflife\.wad|pak0\.pak)$/i }],
    extra: [],
    args: ['-rodir', '/rodir', '-ref', 'soft', '-windowed'],
    help: 'Needed: the <code>valve</code> folder of your Half-Life (Steam). Pick the folder; it is about 500 MB.'
};
