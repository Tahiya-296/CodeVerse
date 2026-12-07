# CodeVerse

CodeVerse is a browser-based workspace for writing and running C, C++, and Java. A React and Monaco frontend sends code and Standard Input to Vercel API functions, which submit it to Judge0 and return the result.

## Render deployment

CodeVerse serves the built React workspace and `POST /api/codeverse-run` from one Node server. The Docker build installs Flex, Bison, GCC and G++, runs the full compiler test suite, and builds the frontend in Render mode. Run uses CodeVerse's six-phase pipeline and interprets the generated target instructions.

The supported subset uses shared educational syntax in C, C++, and Java modes. It covers initialized integers, assignments, arithmetic, nested blocks, conditions, short-circuit logic, loops, and `print(expression)`. Program stdin, general native-language libraries, and float or Boolean variable execution are outside the supported runtime subset.

Build and run the image locally from the repository root:

```sh
docker build -t codeverse-render .
docker run --rm -p 10000:10000 codeverse-render
```

In Render, choose a **Docker Web Service** from the branch containing the Dockerfile. Leave **Root Directory** blank, set **Dockerfile Path** to `./Dockerfile`, use `.` for the build context, leave **Docker Command** blank, and set **Health Check Path** to `/healthz`. Render supplies `PORT`. The service needs no Judge0 credentials.

From the deployed site, verify the shared starter prints `5` in all three modes. Also try `int x = 0; for (int i = 0; i < 3; i = i + 1) { x = x + 2; } print(x);` for output `6`, `int x = ;` for a syntax error, `print(missing);` for a semantic error, and `print(5 / 0);` for a runtime error.

## Vercel Preview demo

The Vercel build on this branch compiles the Flex/Bison front end and CodeVerse runner, runs the compiler tests, and bundles the Linux runner with `/api/codeverse-run`. The preview Run button uses CodeVerse's own TAC interpreter.

The demo supports a shared subset of straight-line integer programs in C, C++, and Java modes. Run the default starter to print `5`. Try `int x = ;` for a syntax diagnostic, `print(missing);` for a semantic diagnostic, or `int x = 0; print(5 / x);` for a runtime diagnostic. Standard Input and control-flow execution are outside this demo.

To run the same compiler locally, install a C11 toolchain, Flex, and Bison 2.7 or newer, then run `node compiler/build.mjs --test`. Start Vite with `VITE_CODEVERSE_LOCAL_DEMO=1` and set the server-only `CODEVERSE_RUNNER_PATH` to the absolute path of the resulting `compiler/build/codeverse-run` executable (`.exe` on Windows). The Judge0 setup below still applies to the existing development mode without that opt-in.


## Features

- Monaco code editor with syntax highlighting, Find, word wrap, and a line and column indicator.
- Separate drafts for each language while the page stays open.
- Multiline Standard Input, program output, compiler and runtime diagnostics, and live execution status.
- Dark and light themes, with the selected theme saved in the browser.
- Responsive layout with panels beside the editor on wider screens and below it on narrow screens.

## Supported languages

C, C++, and Java each open with starter code. C++ is selected when the page first loads. Running code requires a configured Judge0 instance with support for all three languages.

| Language | Starter filename |
| --- | --- |
| C | `welcome.c` |
| C++ | `welcome.cpp` |
| Java | `Main.java` |

## Technology stack

- **React** renders the workspace and updates it as users interact with it.
- **JavaScript and JSX** define how the interface behaves and how its components are structured.
- **CSS** controls spacing, colors, and the responsive layout.
- **Monaco Editor** provides the editing area, syntax highlighting, and Find.
- **Vite** starts the local development server and builds the frontend for production.
- **Vercel Functions** handle code submission and result polling. **Judge0** compiles and runs the code.
- **npm** installs dependencies and runs project scripts.

## Project structure

```text
index.html                            HTML entry page
src/
  main.jsx                            Starts React
  App.jsx                             Assembles the page
  styles.css                          Styles and responsive layout
  components/
    AppHeader.jsx                     Site header
    CodeEditor.jsx                    Editor, language selector, and cursor display
    CompilerWorkspace.jsx             Drafts, Standard Input, Run, and result panels
api/
  execute.js                          Creates a submission
  submissions/[token].js              Retrieves a submission result
member-2/                             Judge0 client, API contract, and backend tests
.env.example                          Server environment variable names
package.json                          Dependencies and npm scripts
package-lock.json                     Exact dependency versions
vite.config.js                        Vite and React plugin configuration
```

## Installation and setup

- Git, to clone the repository.
- Node.js 20.19 or later within the 20.x series, or Node.js 22.12 or later.
- npm, which comes with Node.js.

```sh
git clone https://github.com/Tahiya-296/CodeVerse.git
cd CodeVerse
npm install
```

## Running locally

To work on the editor and UI, start the frontend development server.

```sh
npm run dev
```

Open the URL printed by Vite, usually `http://localhost:5173`. Vite serves the frontend. To run code, use the Vercel CLI from the repository root.

1. Copy `.env.example` to `.env.local` and set `JUDGE0_API_URL`. Set `JUDGE0_LANGUAGE_C`, `JUDGE0_LANGUAGE_CPP`, and `JUDGE0_LANGUAGE_JAVA` to the IDs from your instance’s language listing.
2. Set `JUDGE0_API_KEY` and `JUDGE0_API_HOST` if your provider requires RapidAPI authentication. Keep these values in server-side environment variables.
3. Run `vercel dev`, open the URL it prints, and click Run with a language selected.

See the [backend setup](member-2/README.md) and [API contract](member-2/docs/API_CONTRACT.md) for configuration details.

## Tests

Run `npm test` to check request validation, Judge0 response mapping, and both API handlers using mocked responses.

## Production build and preview

```sh
npm run build
npm run preview
```

The build writes the frontend files to `dist/`. Vite’s preview serves that frontend build. Use the Vercel runtime to test the API routes.

## Current limitations

- Language drafts and Standard Input are held in memory. Reloading the page restores the starter drafts and clears Standard Input.
- The browser waits up to 60 seconds for submission and result retrieval. This deadline is separate from the execution time limit Judge0 applies to the program.
- Live execution depends on the configured Judge0 provider, its supported languages, and its availability.
