'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const html = fs.readFileSync(path.join(__dirname, '../../sniffy/platform/web/shell.html'), 'utf8');
const script = html.match(/<script id="sniffy-startup">([\s\S]*?)<\/script>/)[1];

function setup(qtLoad = async () => {}) {
    const elements = new Map();
    const intervals = new Map();
    for (const id of ['loading', 'screen', 'status', 'progress', 'heading', 'actions', 'login', 'demo', 'hint', 'motto']) {
        elements.set('#' + id, {
            hidden: ['actions', 'login', 'demo'].includes(id),
            inert: id === 'screen',
            style: { visibility: id === 'screen' ? 'hidden' : 'visible' },
            attributes: {},
            setAttribute(name, value) { this.attributes[name] = value; },
            removeAttribute(name) { delete this[name]; }
        });
    }
    const context = vm.createContext({
        document: { querySelector: id => elements.get(id) },
        location: { href: 'https://sniffylab.com/app/beta/' },
        window: { sniffy_entry() {} },
        console: { error() {} },
        setInterval(callback) {
            const id = intervals.size + 1;
            intervals.set(id, callback);
            return id;
        },
        clearInterval(id) { intervals.delete(id); },
        qtLoad,
        fetch: async () => new Response(new Uint8Array([0, 97, 115, 109, 1, 0, 0, 0])),
        Response, ReadableStream, WebAssembly
    });
    vm.runInContext(script, context);
    return { context, element: id => elements.get('#' + id), startup: context.window.sniffyStartup, intervals };
}

test('mottos rotate separately from status and stop on success or error', async () => {
    for (const succeeds of [true, false]) {
        const { context, element, startup, intervals } = setup(async config => { await config.qt.module; });
        await context.startSniffy();
        const initialMotto = element('motto').textContent;
        const status = element('status').textContent;
        for (const callback of intervals.values()) callback();
        assert.notEqual(element('motto').textContent, initialMotto);
        assert.match(element('motto').textContent, /^\(.+\)$/);
        assert.equal(element('status').textContent, status);
        if (succeeds) startup.authenticated();
        else startup.authenticationFailed('Login expired');
        assert.equal(intervals.size, 0);
        if (!succeeds) {
            assert.equal(element('motto').hidden, true);
            assert.equal(element('status').textContent, 'Login expired');
        }
    }
});

for (const tokenFirst of [false, true]) {
    test(`GUI waits for both Qt and token (${tokenFirst ? 'token' : 'Qt'} first)`, async () => {
        let finishQt;
        const { context, element, startup } = setup(async config => {
            await config.qt.module;
            config.qt.onLoaded();
            await new Promise(resolve => { finishQt = resolve; });
        });
        const run = context.startSniffy();
        while (!finishQt) await new Promise(resolve => setImmediate(resolve));
        if (tokenFirst) startup.authenticated();
        else { finishQt(); await run; }
        assert.equal(element('screen').inert, true);
        assert.equal(element('loading').hidden, false);
        if (tokenFirst) { finishQt(); await run; }
        else startup.authenticated();
        assert.equal(element('screen').inert, false);
        assert.equal(element('screen').style.visibility, 'visible');
        assert.equal(element('loading').hidden, true);
        startup.authenticationFailed('Later renewal failure');
        assert.equal(element('loading').hidden, true);
    });
}

test('authentication failure keeps GUI blocked, shows safe text and preserves beta login return', async () => {
    const { context, element, startup } = setup(async config => { await config.qt.module; });
    startup.authenticationFailed('<expired> & try again');
    await context.startSniffy();
    startup.authenticated();
    assert.equal(element('screen').inert, true);
    assert.equal(element('loading').hidden, false);
    assert.equal(element('actions').hidden, false);
    assert.equal(element('login').hidden, false);
    assert.equal(element('status').textContent, '<expired> & try again');
    assert.equal(new URL(element('login').href, 'https://sniffylab.com').searchParams.get('redirect_to'),
        'https://sniffylab.com/app/beta/');
});

test('failed sign-in offers demo mode and demo reveals the workspace through C++ only', async () => {
    const { context, element, startup } = setup(async config => { await config.qt.module; });
    let bridgeCalls = 0;
    startup.continueInDemo = () => { bridgeCalls++; startup.demoStarted(); };
    await context.startSniffy();
    assert.equal(element('demo').hidden, true, 'no demo button before a failure');
    startup.authenticationFailed('Not logged in.');
    assert.equal(element('demo').hidden, false);
    assert.match(element('hint').textContent, /Demo mode/);
    assert.equal(element('screen').inert, true);

    context.continueInDemo();
    assert.equal(bridgeCalls, 1);
    assert.equal(element('demo').disabled, true, 'a second click cannot start demo twice');
    assert.equal(element('screen').inert, false);
    assert.equal(element('screen').style.visibility, 'visible');
    assert.equal(element('loading').hidden, true);

    startup.authenticationFailed('Later renewal failure');
    assert.equal(element('loading').hidden, true, 'a later sign-in failure does not close demo mode');
});

test('demo is not offered without the C++ bridge or for non-login errors', async () => {
    const { context, element, startup } = setup(async config => { await config.qt.module; });
    startup.authenticationFailed('Not logged in.');
    assert.equal(element('demo').hidden, true, 'bridge not registered yet');
    assert.equal(element('hint').textContent, 'Your workspace opens after secure sign-in.');
    context.continueInDemo();
    await context.startSniffy();
    assert.equal(element('screen').inert, true, 'the click without a bridge does nothing');

    for (const failure of ['http', 'exit']) {
        let exit;
        const run = setup(async config => { await config.qt.module; exit = config.qt.onExit; });
        run.startup.continueInDemo = () => run.startup.demoStarted();
        if (failure === 'http') run.context.fetch = async () => new Response('', { status: 503 });
        await run.context.startSniffy();
        if (failure === 'exit') exit({ crashed: true, text: 'Runtime failure' });
        assert.equal(run.element('demo').hidden, true);
        run.context.continueInDemo();
        run.startup.demoStarted();
        assert.equal(run.element('screen').inert, true, `${failure} error stays blocked`);
    }
});

test('download, compilation and script errors never reveal the GUI', async () => {
    for (const failure of ['http', 'script', 'network', 'compile']) {
        const { context, element, startup } = setup(async config => { await config.qt.module; });
        if (failure === 'script') context.window.sniffy_entry = undefined;
        else if (failure === 'http') context.fetch = async () => new Response('', { status: 503 });
        else if (failure === 'network') context.fetch = async () => { throw new Error('Offline'); };
        else context.fetch = async () => new Response('not wasm');
        await context.startSniffy();
        startup.authenticated();
        assert.equal(element('screen').inert, true);
        assert.equal(element('actions').hidden, false);
        assert.ok(element('status').textContent.length > 0);
        if (failure === 'http') assert.match(element('status').textContent, /HTTP 503/);
        if (failure === 'script') assert.match(element('status').textContent, /application scripts/);
        if (failure === 'network') assert.match(element('status').textContent, /Offline/);
    }
});

test('runtime exit shows an error even after sign-in', async () => {
    let exit;
    const { context, element, startup } = setup(async config => {
        await config.qt.module;
        exit = config.qt.onExit;
    });
    await context.startSniffy();
    startup.authenticated();
    exit({ crashed: true, text: 'Runtime failure' });
    assert.equal(element('screen').inert, true);
    assert.equal(element('actions').hidden, false);
    assert.match(element('status').textContent, /Runtime failure/);
});

test('download reports real progress without using compressed length as the total', async () => {
    for (const compressed of [false, true]) {
        const { context, element } = setup();
        const bytes = new Uint8Array([0, 97, 115, 109, 1, 0, 0, 0]);
        const updates = [];
        context.fetch = async () => new Response(new ReadableStream({
            start(controller) { controller.enqueue(bytes.subarray(0, 4)); },
            pull(controller) { controller.enqueue(bytes.subarray(4)); controller.close(); }
        }), { headers: {
            'Content-Length': compressed ? '2' : '8',
            ...(compressed ? { 'Content-Encoding': 'gzip' } : {})
        } });
        context.WebAssembly = { compileStreaming: async response => {
            const reader = response.body.getReader();
            while (!(await reader.read()).done) {
                updates.push({ value: element('progress').value, text: element('status').textContent });
            }
        } };
        await context.downloadModule();
        assert.equal(updates.length, 2);
        if (compressed) {
            assert.ok(updates.every(update => update.value === undefined && /MB/.test(update.text)));
        } else {
            assert.deepEqual(updates.map(update => update.value), [50, 100]);
        }
        assert.equal(element('progress').value, undefined, 'startup is indeterminate after download');
    }
});
