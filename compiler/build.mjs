import { mkdirSync } from 'node:fs'
import { spawnSync } from 'node:child_process'
import { fileURLToPath } from 'node:url'
import assert from 'node:assert/strict'

const directory = fileURLToPath(new URL('.', import.meta.url))
const windows = process.platform === 'win32'
const bison = process.env.BISON || (windows ? 'win_bison' : 'bison')
const flex = process.env.FLEX || (windows ? 'win_flex' : 'flex')
const cc = process.env.CC || 'gcc'
const ar = process.env.AR || 'ar'
const executable = windows ? 'build/codeverse-parse.exe' : 'build/codeverse-parse'
const runnerExecutable = windows ? 'build/codeverse-run.exe' : 'build/codeverse-run'

function run(command, args) {
  const result = spawnSync(command, args, { cwd: directory, stdio: 'inherit' })
  if (result.error) {
    console.error(`${command}: ${result.error.message}`)
    process.exit(1)
  }
  if (result.status !== 0) process.exit(result.status || 1)
}

function runTacTests(command) {
  const result = spawnSync(command, [], { cwd: directory, encoding: 'utf8' })
  if (result.error) throw result.error
  if (result.status !== 0) {
    process.stderr.write(result.stderr || '')
    process.exit(result.status || 1)
  }
  const output = result.stdout.replace(/\r\n/g, '\n')
  const block = (begin, end) => {
    const match = output.match(new RegExp(`${begin}\\n([\\s\\S]*?)${end}\\n`))
    assert.ok(match, `TAC test output must contain ${begin}/${end}`)
    return match[1]
  }
  const assertTargetsDefined = listing => {
    const labels = new Set([...listing.matchAll(/^L(\d+):$/gm)].map(match => match[1]))
    const targets = [...listing.matchAll(/(?:goto |goto )(?:L)(\d+)/g)].map(match => match[1])
    for (const target of targets) assert.ok(labels.has(target), `jump target L${target} must be defined`)
  }
  for (let i = 0; i < 3; i++) {
    const listing = block(`TAC_LANG_${i}_BEGIN`, `TAC_LANG_${i}_END`)
    const symbol = listing.match(/^decl s(\d+)$/m)?.[1]
    assert.ok(symbol, `language ${i} TAC must declare its bound symbol`)
    assert.equal(listing, `decl s${symbol}\ns${symbol} = #2\nt0 = s${symbol} + #3\ns${symbol} = t0\nprint s${symbol}\\n\n`)
  }
  for (let i = 0; i < 3; i++) {
    const listing = block(`TAC_IF_LANG_${i}_BEGIN`, `TAC_IF_LANG_${i}_END`)
    const symbol = listing.match(/^decl s(\d+)$/m)?.[1]
    assert.ok(symbol)
    assert.equal(listing, `decl s${symbol}\ns${symbol} = #0\ngoto L0\nL0:\n${symbol ? `s${symbol}` : ''} = #1\ngoto L1\nL2:\ns${symbol} = #2\nL1:\nprint s${symbol}\\n\n`)
    assertTargetsDefined(listing)
  }
  const shadow = block('TAC_SHADOW_BEGIN', 'TAC_SHADOW_END')
  const slots = [...shadow.matchAll(/^decl s(\d+)$/gm)].map(match => match[1])
  assert.equal(slots.length, 2)
  assert.notEqual(slots[0], slots[1], 'shadowed declarations must have distinct symbol slots')
  const [outer, inner] = slots
  assert.equal(shadow, `decl s${outer}\ns${outer} = #1\ndecl s${inner}\ns${inner} = #2\nt0 = s${inner} + #3\ns${inner} = t0\nt1 = s${outer} + #4\ns${outer} = t1\nprint s${outer}\\n\n`)
  const bounds = block('TAC_BOUNDS_BEGIN', 'TAC_BOUNDS_END')
  const boundarySlots = bounds.match(/^decl s(\d+)\ns\1 = #-2147483648\ndecl s(\d+)\ns\2 = #2147483647\nprint s\1\\n\n$/)
  assert.ok(boundarySlots, 'TAC must list both signed 32-bit boundaries')
  assert.notEqual(boundarySlots[1], boundarySlots[2], 'boundary declarations require different slots')

  const zeroWhile = block('TAC_ZERO_WHILE_BEGIN', 'TAC_ZERO_WHILE_END')
  const zeroSymbol = zeroWhile.match(/^decl s(\d+)$/m)?.[1]
  assert.ok(zeroSymbol)
  assert.equal(zeroWhile, `decl s${zeroSymbol}\ns${zeroSymbol} = #0\ngoto L1\nL0:\ns${zeroSymbol} = #1\nL1:\nL2:\ngoto L4\nL3:\nt0 = s${zeroSymbol} + #1\ns${zeroSymbol} = t0\ngoto L2\nL4:\nprint s${zeroSymbol}\\n\n`)
  assertTargetsDefined(zeroWhile)

  const forOrder = block('TAC_FOR_ORDER_BEGIN', 'TAC_FOR_ORDER_END')
  const forSymbol = forOrder.match(/^decl s(\d+)$/m)?.[1]
  assert.ok(forSymbol)
  assert.equal(forOrder, `decl s${forSymbol}\ns${forSymbol} = #0\ns${forSymbol} = #0\nL0:\nif s${forSymbol} < #2 goto L1\ngoto L2\nL1:\nprint s${forSymbol}\\n\nt0 = s${forSymbol} + #1\ns${forSymbol} = t0\ngoto L0\nL2:\nprint s${forSymbol}\\n\n`)
  assertTargetsDefined(forOrder)

  const nested = block('TAC_NESTED_LOOPS_BEGIN', 'TAC_NESTED_LOOPS_END')
  const nestedSlots = [...nested.matchAll(/^decl s(\d+)$/gm)].map(match => match[1])
  assert.equal(nestedSlots.length, 3)
  assert.equal(new Set(nestedSlots).size, 3, 'nested shadowing loops must use distinct symbol slots')
  assertTargetsDefined(nested)

  const falseAnd = block('TAC_FALSE_AND_BEGIN', 'TAC_FALSE_AND_END')
  const falseAndSymbol = falseAnd.match(/^decl s(\d+)$/m)?.[1]
  assert.ok(falseAndSymbol)
  assert.equal(falseAnd, `decl s${falseAndSymbol}\ns${falseAndSymbol} = #1\ngoto L1\nL2:\nif s${falseAndSymbol} < #2 goto L0\ngoto L1\nL0:\ns${falseAndSymbol} = #3\nL1:\nprint s${falseAndSymbol}\\n\n`)
  assertTargetsDefined(falseAnd)

  const trueOr = block('TAC_TRUE_OR_BEGIN', 'TAC_TRUE_OR_END')
  const trueOrSymbol = trueOr.match(/^decl s(\d+)$/m)?.[1]
  assert.ok(trueOrSymbol)
  assert.equal(trueOr, `decl s${trueOrSymbol}\ns${trueOrSymbol} = #1\ngoto L0\nL2:\nif s${trueOrSymbol} < #2 goto L0\ngoto L1\nL0:\ns${trueOrSymbol} = #3\nL1:\nprint s${trueOrSymbol}\\n\n`)
  assertTargetsDefined(trueOr)

  for (const name of ['TAC_TRUE_AND', 'TAC_FALSE_OR']) {
    const listing = block(`${name}_BEGIN`, `${name}_END`)
    assert.match(listing, /goto L2\nL2:\nif s\d+ < #2 goto L0\ngoto L1\n/,
      `${name} must branch to the RHS before evaluating it`)
    assertTargetsDefined(listing)
  }

  const negated = block('TAC_NOT_BEGIN', 'TAC_NOT_END')
  assert.match(negated, /if s\d+ < #2 goto L1\ngoto L0\n/,
    'logical NOT must swap the true and false destinations')
  const comparisons = block('TAC_COMPARISONS_BEGIN', 'TAC_COMPARISONS_END')
  for (const operator of ['<', '<=', '>', '>=', '==', '!='])
    assert.ok(comparisons.includes(` ${operator} `), `comparison ${operator} must appear in TAC`)
  assertTargetsDefined(negated)
  assertTargetsDefined(comparisons)
  process.stdout.write(output)
}

mkdirSync(new URL('./build/', import.meta.url), { recursive: true })
run(bison, ['--defines=build/parser.h', '--output=build/parser.c', 'parser.y'])
run(flex, ['-o', 'build/lexer.c', 'lexer.l'])

const flags = ['-std=c11', '-Wall', '-Wextra', '-pedantic', '-I.', '-Ibuild']
const librarySources = ['tac.c', 'optimize.c', 'target.c', 'semantic.c', 'symbol_table.c', 'frontend.c', 'build/parser.c', 'build/lexer.c']
const objects = librarySources.map(source => `build/${source.split('/').pop().replace(/\.c$/, '.o')}`)
librarySources.forEach((source, index) => {
  run(cc, [...flags, '-c', source, '-o', objects[index]])
})
run(ar, ['rcs', 'build/libcodeverse.a', ...objects])
run(cc, [...flags, 'main.c', 'build/libcodeverse.a', '-o', executable])
run(cc, [...flags, 'run.c', 'build/libcodeverse.a', '-o', runnerExecutable])

if (process.argv.includes('--test')) {
  run(cc, [...flags, 'tests/ast.c', 'build/libcodeverse.a', '-o', 'build/ast-test' + (windows ? '.exe' : '')])
  run(windows ? 'build/ast-test.exe' : 'build/ast-test', [])
  run(cc, [...flags, 'tests/symbol_table.c', 'symbol_table.c', '-o', 'build/symbol-table-test' + (windows ? '.exe' : '')])
  run(windows ? 'build/symbol-table-test.exe' : 'build/symbol-table-test', [])
  run(cc, [...flags, '-DCODEVERSE_SEMANTIC_TEST_WITH_PARSER', 'tests/semantic.c', 'build/libcodeverse.a', '-o', 'build/semantic-test' + (windows ? '.exe' : '')])
  run(windows ? 'build/semantic-test.exe' : 'build/semantic-test', [])
  run(cc, [...flags, 'tests/tac.c', 'build/libcodeverse.a', '-o', 'build/tac-test' + (windows ? '.exe' : '')])
  runTacTests(windows ? 'build/tac-test.exe' : 'build/tac-test')
  run(process.execPath, ['tests/run.mjs'])
  run(process.execPath, ['tests/run-tac.mjs'])
  run(cc, [...flags, 'tests/phases.c', 'build/libcodeverse.a', '-o', 'build/phases-test' + (windows ? '.exe' : '')])
  run(process.execPath, ['tests/phases.mjs'])
}
