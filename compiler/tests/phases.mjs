import assert from 'node:assert/strict'
import { spawnSync } from 'node:child_process'
import { fileURLToPath } from 'node:url'

const suffix = process.platform === 'win32' ? '.exe' : ''
const executable = fileURLToPath(new URL('../build/phases-test' + suffix, import.meta.url))
const result = spawnSync(executable, [], { encoding: 'utf8', timeout: 5_000 })
if (result.error) throw result.error
assert.equal(result.status, 0, result.stderr)

const output = result.stdout.replace(/\r\n/g, '\n')
function block(name) {
  const match = output.match(new RegExp(`${name}_BEGIN\\n([\\s\\S]*?)${name}_END\\n`))
  assert.ok(match, `missing ${name} test output`)
  return match[1]
}

for (const [name, expected] of [
  ['CONSTANTS', '5\n5\n6\n-3\n-1\n0\n'],
  ['VARIABLE', '5\n'],
  ['ZERO', '7\n'],
  ['MOD_ZERO', '7\n'],
  ['OVERFLOW', '7\n'],
  ['DIV_OVERFLOW', '7\n'],
  ['SHORT_CIRCUIT', '5\n'],
]) {
  assert.equal(block(name + '_BEFORE'), expected, name + ' before optimization')
  assert.equal(block(name + '_AFTER'), expected, name + ' after optimization')
}
const folded = ['#5', '#5', '#6', '#-3', '#-1', '#0']
  .flatMap((value, index) => [`${2 * index} MOV t${index} ${value}\n`, `${2 * index + 1} PRINT t${index}\n`]).join('')
assert.equal(block('FOLDED_TARGET'), folded)
console.log('PASS constant folding preserves output, runtime errors, and short-circuit behavior')

assert.equal(block('LOOP_LIST'), [
  '0 DECL s1', '1 MOV s1 #0', '2 BLT s1 #2 @4', '3 JMP @7',
  '4 ADD t0 s1 #1', '5 MOV s1 t0', '6 JMP @2', '7 JMP @9', '8 PRINT #99',
  '9 PRINT s1',
].join('\n') + '\n')
assert.equal(block('LOOP_OUTPUT'), '2\n')
assert.equal(block('END_JUMP_LIST'), '0 JMP @2\n1 PRINT #1\n')
assert.equal(block('END_JUMP_OUTPUT'), '')
console.log('PASS target lowering resolves branches, loop back edges, and jumps to program end')
