import { constants, createReadStream } from 'node:fs'
import { access, stat } from 'node:fs/promises'
import { createServer } from 'node:http'
import { extname } from 'node:path'
import { pipeline } from 'node:stream/promises'
import { fileURLToPath } from 'node:url'
import { createCodeVerseRunHandler } from './codeverse-run.js'

const executable = process.platform === 'win32' ? 'codeverse-run.exe' : 'codeverse-run'
const runner = new URL('../compiler/build/' + executable, import.meta.url)
const dist = new URL('../dist/', import.meta.url)
const index = new URL('index.html', dist)

await access(runner, constants.X_OK)
await access(index, constants.R_OK)

const runCode = createCodeVerseRunHandler(fileURLToPath(runner))
const mimeTypes = {
  '.html': 'text/html; charset=utf-8',
  '.js': 'text/javascript; charset=utf-8',
  '.css': 'text/css; charset=utf-8',
  '.woff2': 'font/woff2',
  '.svg': 'image/svg+xml',
  '.png': 'image/png',
}

function respond(response, status, text, headOnly = false) {
  response.writeHead(status, { 'Content-Type': 'text/plain; charset=utf-8' })
  response.end(headOnly ? undefined : text + '\n')
}

const server = createServer(async (request, response) => {
  const path = request.url.split('?', 1)[0]
  if (path === '/api/codeverse-run') return runCode(request, response)

  const headOnly = request.method === 'HEAD'
  if (!headOnly && request.method !== 'GET') {
    response.setHeader('Allow', 'GET, HEAD')
    return respond(response, 405, 'Method not allowed')
  }
  if (path === '/healthz') return respond(response, 200, 'ok', headOnly)

  // Vite emits the site's scripts, styles, and editor workers in dist/assets.
  const asset = /^\/assets\/([A-Za-z0-9][A-Za-z0-9._-]*)$/.exec(path)
  const filename = path === '/' || path === '/index.html' ? 'index.html' : asset?.[1]
  const type = filename && mimeTypes[extname(filename)]
  if (!type) return respond(response, 404, 'Not found', headOnly)

  const file = new URL(asset ? 'assets/' + filename : filename, dist)
  try {
    const info = await stat(file)
    if (!info.isFile()) return respond(response, 404, 'Not found', headOnly)
    response.writeHead(200, { 'Content-Type': type, 'Content-Length': info.size })
    if (headOnly) response.end()
    else await pipeline(createReadStream(file), response)
  } catch (error) {
    if (!response.destroyed && !response.headersSent) {
      if (error.code === 'ENOENT') respond(response, 404, 'Not found', headOnly)
      else respond(response, 500, 'Could not serve this file', headOnly)
    }
  }
})

const port = Number(process.env.PORT || 10000)
server.listen(port, '0.0.0.0', () => console.log(`CodeVerse listening on port ${server.address().port}`))
