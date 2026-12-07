import { defineConfig, loadEnv } from 'vite'
import react from '@vitejs/plugin-react'
import { codeverseDemo } from './dev/codeverse-demo.js'

export default defineConfig(({ command, mode }) => {
  const env = loadEnv(mode, process.cwd(), ['VITE_CODEVERSE_LOCAL_DEMO', 'CODEVERSE_RUNNER_PATH'])
  const demo = command === 'serve' && env.VITE_CODEVERSE_LOCAL_DEMO === '1'

  return {
    plugins: demo ? [react(), codeverseDemo(env.CODEVERSE_RUNNER_PATH)] : [react()],
  }
})
