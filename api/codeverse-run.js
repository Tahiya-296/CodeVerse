import { resolve } from 'node:path'
import { createCodeVerseRunHandler } from '../server/codeverse-run.js'

const executable = process.platform === 'win32' ? 'codeverse-run.exe' : 'codeverse-run'
const runner = resolve(process.cwd(), 'compiler', 'build', executable)

export default createCodeVerseRunHandler(runner)
