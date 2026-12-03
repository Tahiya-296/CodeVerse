# CodeVerse

CodeVerse is a frontend-only project for writing and editing C, C++, and Java in a browser. It brings a code editor, a Standard Input field, and result panels together in one workspace.

## Features

- Monaco code editor with syntax highlighting, Find, word wrap, and a line and column indicator.
- Separate drafts for each language while the page stays open.
- Multiline Standard Input field and dedicated Output and Error panels.
- Responsive layout with panels beside the editor on wider screens and below it on narrow screens.

## Supported languages

C, C++, and Java support editing and syntax highlighting only. Each language opens with starter code, and C++ is selected when the page first loads.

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

The current frontend requires no environment variables or backend service.

## Running locally

From the project folder, start the development server.

```sh
npm run dev
```

Open the URL printed by Vite, usually `http://localhost:5173`. Choose a language, edit its starter code, and try entering multiple lines in Standard Input.

## Production build and preview

```sh
npm run build
npm run preview
```

The build writes the frontend files to `dist/`. To inspect that build locally, open the URL printed by the preview command.

## Current limitations

**Run is a placeholder. It does not compile or execute code.** The workspace initially displays “Execution service not connected.” Clicking Run adds “No code was run.” The Output panel continues to show “No output yet.” and the Error panel continues to show “No error results yet.”

Language drafts and Standard Input are held in memory. Reloading the page restores the starter drafts and clears Standard Input.

## Future backend integration

A future backend could receive the selected language, source code, and Standard Input, then send output or errors back to the workspace.

---

### Backend and Judge0 (Member 2)

Member 2 backend work for the existing React and Vite application. The backend will use Vercel serverless functions and Judge0; submitted source code will never run inside the CodeVerse Node.js process.

### Architecture

- `api/execute.js` accepts the workspace's current `language`, `sourceCode`, and `input` fields and creates a Judge0 submission.
- `api/submissions/[token].js` retrieves one submission result so clients can poll while Judge0 processes it.
- `member-2/services/` contains Judge0 HTTP integration.
- `member-2/utils/` contains language mapping and request validation.
- `member-2/tests/` contains backend tests that can mock Judge0.
- `member-2/docs/API_CONTRACT.md` defines the frontend-facing contract.

The current frontend uses `c`, `cpp`, and `java` language identifiers. Its Run workflow posts the selected language, source code, and standard input to `POST /api/execute`, then polls `GET /api/submissions/:token` and displays stdout and compiler/runtime errors in the existing result areas.

### Environment

Configure these server-side Vercel environment variables for the selected Judge0 provider:

- `JUDGE0_API_URL`: base URL for the Judge0 API, including any required `/api` path.
- `JUDGE0_API_KEY`: provider API key, if required.
- `JUDGE0_API_HOST`: provider host header, if required.
- `JUDGE0_LANGUAGE_C`, `JUDGE0_LANGUAGE_CPP`, `JUDGE0_LANGUAGE_JAVA`: IDs from the configured instance's language listing.

The service sends `JUDGE0_API_KEY` as `X-RapidAPI-Key` and `JUDGE0_API_HOST` as `X-RapidAPI-Host` when set. Only set credentials required by your provider. Never add secrets to Vite variables or client code. Confirm each language ID against the configured instance's `/languages` listing before use. No Judge0 URL or credentials are configured in this repository, so no IDs are assumed and live connectivity has not been claimed.

Copy `.env.example` to `.env.local` for local server-side configuration. Local `.env*` files are ignored by Git. Do not commit them.

### Local development

Vite alone does not serve Vercel `/api` functions. Install/use the Vercel CLI and run `npx vercel dev` from the repository root to exercise the Vercel functions with the Vite frontend. `npm run dev` remains the frontend-only workflow. Provide server-side settings through Vercel environment variables or a local `.env.local` file (never a `VITE_` variable).

### API and testing

`member-2/services/judge0Service.js` provides asynchronous submission creation and result retrieval. It passes stdin, applies CPU, wall-time, and memory limits, validates provider responses, and maps network, timeout, authentication, rate-limit, and provider errors to safe service errors. Run `npm test` for dependency-free tests with mocked responses; these do not prove live provider connectivity. Live checks require valid server-side provider configuration.

Read [the API contract](docs/API_CONTRACT.md) for the frontend-facing request, result, and error shapes. Polling runs once per second for up to 30 seconds; a still-processing submission is reported as taking longer than expected.

### Deployment

Deploy the repository through Vercel with the root directory set to this project. Add the required Judge0 variables in Vercel's server-side Environment Variables settings for each target environment. Vercel discovers functions under the root `api/` directory; the frontend and Vite build remain in their current locations.
