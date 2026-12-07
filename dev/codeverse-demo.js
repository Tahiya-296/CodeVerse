import { createCodeVerseRunHandler } from '../server/codeverse-run.js'

export function codeverseDemo(runnerPath) {
  return {
    name: 'codeverse-local-demo',
    apply: 'serve',
    configureServer(server) {
      server.middlewares.use('/api/codeverse-run', createCodeVerseRunHandler(runnerPath))
    },
  }
}
