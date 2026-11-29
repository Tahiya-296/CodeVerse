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
