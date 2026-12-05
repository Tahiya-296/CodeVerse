import { mkdirSync } from 'node:fs'
import { spawnSync } from 'node:child_process'
import { fileURLToPath } from 'node:url'

const directory = fileURLToPath(new URL('.', import.meta.url))
const windows = process.platform === 'win32'
const bison = process.env.BISON || (windows ? 'win_bison' : 'bison')
const flex = process.env.FLEX || (windows ? 'win_flex' : 'flex')
const cc = process.env.CC || 'gcc'
const ar = process.env.AR || 'ar'
const executable = windows ? 'build/codeverse-parse.exe' : 'build/codeverse-parse'

function run(command, args) {
  const result = spawnSync(command, args, { cwd: directory, stdio: 'inherit' })
  if (result.error) {
    console.error(`${command}: ${result.error.message}`)
    process.exit(1)
  }
  if (result.status !== 0) process.exit(result.status || 1)
}

mkdirSync(new URL('./build/', import.meta.url), { recursive: true })
run(bison, ['--defines=build/parser.h', '--output=build/parser.c', 'parser.y'])
run(flex, ['-o', 'build/lexer.c', 'lexer.l'])

const flags = ['-std=c11', '-Wall', '-Wextra', '-pedantic', '-I.', '-Ibuild']
const librarySources = ['frontend.c', 'build/parser.c', 'build/lexer.c']
const objects = librarySources.map(source => `build/${source.split('/').pop().replace(/\.c$/, '.o')}`)
librarySources.forEach((source, index) => {
  run(cc, [...flags, '-c', source, '-o', objects[index]])
})
run(ar, ['rcs', 'build/libcodeverse.a', ...objects])
run(cc, [...flags, 'main.c', 'build/libcodeverse.a', '-o', executable])

if (process.argv.includes('--test')) {
  run(cc, [...flags, 'tests/ast.c', 'build/libcodeverse.a', '-o', 'build/ast-test' + (windows ? '.exe' : '')])
  run(process.execPath, ['tests/run.mjs'])
}
