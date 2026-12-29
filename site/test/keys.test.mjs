// Which keys a page holds down, and where each of them is.
import test from 'node:test';
import assert from 'node:assert/strict';
import {KeysHeld, keyPlace} from '../../gallery/web/keys.mjs';

const at = letter => letter.codePointAt(0), ENTER = 0x110001;

test('a key is where a US keyboard has it, whatever it types', () => {
    for (const [code, place] of [['KeyW', 'w'], ['KeyA', 'a'], ['Digit1', '1'], ['Digit0', '0'], ['Space', ' '], ['Slash', '/'], ['Quote', "'"], ['Backslash', '\\'], ['Backquote', '`']])
        assert.equal(keyPlace(code, at('z')), at(place), code);
    assert.equal(keyPlace('Enter', ENTER), ENTER);
});

test('the number pad, a key a US keyboard does not have and a keyboard on the screen have no place', () => {
    for (const [code, key] of [['Numpad8', at('8')], ['NumpadEnter', ENTER], ['IntlBackslash', at('<')], ['IntlYen', at('\\')], ['', at('w')], ['KeyWW', at('w')], ['toString', at('w')]])
        assert.equal(keyPlace(code, key), 0, code);
});

test('a key keeps its name until it comes up, and comes up once', () => {
    const keys = new KeysHeld();
    assert.equal(keys.down({code: 'KeyW'}, at('W')), at('w'));
    assert.equal(keys.down({code: 'KeyD'}, at('d')), at('d'));
    keys.down({code: 'KeyW'}, at('W'));                                        // a repeat
    assert.deepEqual(keys.up({key: 'w', code: 'KeyW'}), [{key: at('W'), place: at('w')}]);
    assert.deepEqual(keys.up({key: 'w', code: 'KeyW'}), []);
    assert.deepEqual(keys.up({key: 'Shift', code: 'ShiftLeft'}), []);
    assert.deepEqual(keys.all(), [{key: at('d'), place: at('d')}]);
    assert.deepEqual(keys.all(), []);
});

test('the two Enter keys are two keys, and Command lets go of all', () => {
    const keys = new KeysHeld();
    keys.down({code: 'Enter'}, ENTER);
    keys.down({code: 'NumpadEnter'}, ENTER);
    assert.deepEqual(keys.up({key: 'Enter', code: 'NumpadEnter'}), [{key: ENTER, place: 0}]);
    keys.down({code: 'KeyA'}, at('a'));
    assert.deepEqual(keys.up({key: 'Meta', code: 'MetaLeft'}).map(k => k.key), [ENTER, at('a')]);
    assert.deepEqual(keys.up({key: 'a', code: 'KeyA'}), []);
});

test('a key without a code cannot come up, so it is not held', () => {
    const keys = new KeysHeld();
    assert.equal(keys.down({code: ''}, at('w')), 0);
    assert.deepEqual(keys.all(), []);
});
