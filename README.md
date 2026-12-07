# CodeVerse

CodeVerse is a browser-based educational compiler with C, C++, and Java modes. The React, Vite, and Monaco workspace uses CodeVerse's own compiler on Render.

[Open the live workspace](https://codeverse-7c3d.onrender.com/)

## Supported programs

All three modes can run this shared starter:

```c
int x = 2;
x = x + 3;
print(x);
```

It prints `5` followed by a newline. The workspace uses `welcome.c`, `welcome.cpp`, and `Main.java` for the three modes, and keeps a separate draft for each while the page is open.

The supported runtime subset includes initialized signed 32-bit integers, assignments, arithmetic, nested blocks, comparisons, short-circuit logical conditions, `if`/`else`, `while`, `for`, and `print(expression);`. Program input, float or Boolean variables, and conventional C/C++ output statements such as `printf()` and `cout` are outside this subset.

## Six compiler phases

1. **Lexical analysis** — Flex turns source text into tokens.
2. **Syntax analysis** — Bison checks the grammar and builds an abstract syntax tree (AST).
3. **Semantic analysis** — The symbol table tracks variable declarations and scopes. The analyzer checks types and resolves variable references and assignment targets.
4. **Intermediate code generation** — The compiler lowers the AST to three-address code (TAC).
5. **Code optimization** — Constant folding simplifies arithmetic on literals while preserving runtime errors and short-circuit behavior.
6. **Target code generation** — TAC becomes instructions for CodeVerse's educational virtual machine, which executes them and produces output.

See the [compiler guide](compiler/README.md) and [Member 2 semantic analysis notes](member-2/README.md) for implementation details.

## Run locally or deploy on Render

Build and run the same Docker configuration used by Render from the repository root:

```sh
docker build -t codeverse-render .
docker run --rm -p 127.0.0.1:10000:10000 codeverse-render
```

Open [localhost on port 10000](http://localhost:10000/). The Dockerfile installs Flex, Bison, GCC, and G++, runs the compiler tests, builds the frontend in Render mode, and starts `server/render.js`.

On Render, use a **Docker Web Service** with Dockerfile path `./Dockerfile`, build context `.`, and health check path `/healthz`. Leave Root Directory and Docker Command blank for this repository layout. Render supplies `PORT`. The service needs no Judge0 credentials.

For local development outside Docker, use Node.js 20.19 or later in the 20.x series, or Node.js 22.12 or later, plus Flex, Bison 2.7 or later, a C11 compiler, and an archiver.

```sh
npm ci
node compiler/build.mjs --test
npm run build -- --mode render
node server/render.js
```

For Vite development with native execution, first build the runner, then set `VITE_CODEVERSE_LOCAL_DEMO=1` and server-side `CODEVERSE_RUNNER_PATH` to the absolute path of `compiler/build/codeverse-run` (`codeverse-run.exe` on Windows), and run `npm run dev`. The Vercel preview configuration also builds its own runner for `/api/codeverse-run`.

## Native compiler API

Send JSON to `POST /api/codeverse-run` with `Content-Type: application/json`.

```json
{
  "language": "c",
  "sourceCode": "int x = 2; x = x + 3; print(x);",
  "input": ""
}
```

The shared [request validator](member-2/utils/validation.js) accepts `c`, `cpp`, and `java` and requires nonempty source. Source is limited to 100 KiB and the JSON body to 180 KiB. The native runner accepts `input` omitted or empty and applies a three-second execution timeout.

A completed request returns HTTP 200 with `success: true`, `stdout`, `stderr`, and a `status` of `success`, `compile-error`, or `runtime-error`. Check `status` to distinguish program output from a compilation or runtime diagnostic. Invalid requests and runner failures use `{ "success": false, "error": { "message": "…" } }` with an HTTP error status. A runner timeout returns HTTP 504.

## Testing

- `node compiler/build.mjs --test` exercises the compiler phases, diagnostics, and native runner.
- `npm test` exercises shared request validation and the legacy Judge0 client and handlers with mocked responses.
- `npm run build -- --mode render` builds the frontend with the native endpoint active.
- For a deployed smoke test, check `GET /healthz`, run the starter in all three modes, and try `int x = ;`, `print(missing);`, and `print(5 / 0);` for syntax, semantic, and runtime diagnostics.

## Legacy Judge0 integration

The previous Vercel integration remains in the repository for reference and compatibility. It submits programs through `POST /api/execute` and polls `GET /api/submissions/:token`. Its request, result, and error formats are documented in the [legacy API contract](member-2/docs/API_CONTRACT.md), and its tests mock the provider.

For that legacy workflow, [.env.example](.env.example) lists the server-side settings. Configure `JUDGE0_API_URL` and the `JUDGE0_LANGUAGE_C`, `JUDGE0_LANGUAGE_CPP`, and `JUDGE0_LANGUAGE_JAVA` IDs for the chosen provider. Supply `JUDGE0_API_KEY` and `JUDGE0_API_HOST` only if the provider requires them. Keep credentials in server-side environment variables or an ignored `.env.local` file. Render uses the native compiler API described above.

See [frontend development progress](DEVELOPMENT_PROGRESS.md) for earlier milestones.
