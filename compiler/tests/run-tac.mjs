import assert from 'node:assert/strict'
import { spawnSync } from 'node:child_process'
import { fileURLToPath } from 'node:url'

const windows = process.platform === 'win32'
const executable = fileURLToPath(new URL('../build/codeverse-run' + (windows ? '.exe' : ''), import.meta.url))
const languages = ['c', 'cpp', 'java']

function run(language, source) {
  const result = spawnSync(executable, [language], {
    input: source,
    encoding: 'utf8',
    timeout: 5000
  })
  if (result.error) throw result.error
  return result
}

for (const language of languages) {
  let result = run(language, 'int x = 2; x = x + 3; print(x);')
  assert.equal(result.status, 0, `${language} success case: ${result.stderr}`)
  assert.equal(result.stdout, '5\n', `${language} stdout`)
  assert.equal(result.stderr, '', `${language} stderr`)

  result = run(language, 'int x = ;')
  assert.equal(result.status, 1, `${language} syntax case`)
  assert.equal(result.stdout, '', `${language} syntax stdout`)
  assert.match(result.stderr, /syntax error/i, `${language} syntax diagnostic`)

  result = run(language, 'print(missing);')
  assert.equal(result.status, 1, `${language} semantic case`)
  assert.equal(result.stdout, '', `${language} semantic stdout`)
  assert.match(result.stderr, /semantic error.*SEM001.*undeclared identifier/i,
    `${language} semantic diagnostic`)

  result = run(language, 'int x = 0; print(5 / x);')
  assert.equal(result.status, 2, `${language} division-by-zero case`)
  assert.equal(result.stdout, '', `${language} runtime stdout`)
  assert.match(result.stderr, /runtime error: division by zero/i,
    `${language} runtime diagnostic`)

  result = run(language, 'int x = 2147483647; x = x + 1; print(x);')
  assert.equal(result.status, 2, `${language} overflow case`)
  assert.equal(result.stdout, '', `${language} overflow stdout`)
  assert.match(result.stderr, /runtime error: signed 32-bit integer overflow/i,
    `${language} overflow diagnostic`)

  result = run(language, 'int x = -2147483648; x = -x; print(x);')
  assert.equal(result.status, 2, `${language} negation-overflow case`)
  assert.equal(result.stdout, '', `${language} negation-overflow stdout`)
  assert.match(result.stderr, /runtime error: signed 32-bit integer overflow/i,
    `${language} negation-overflow diagnostic`)
}

console.log('PASS codeverse-run success, syntax, semantic, division, and overflow cases in c/cpp/java')
