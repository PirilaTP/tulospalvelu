import { defineConfig } from 'vite';
import react from '@vitejs/plugin-react';

// Served from a sub-path (e.g. /announcer/ in the demo container), so every
// asset URL must be relative rather than from the site root.
export default defineConfig({
  base: './',
  plugins: [react()],
  build: { outDir: 'dist', emptyOutDir: true },
});
