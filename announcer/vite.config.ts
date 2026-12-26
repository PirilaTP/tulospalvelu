import { defineConfig } from 'vite';
import react from '@vitejs/plugin-react';

// Served by webadmin from /announcer/, so every asset URL must be relative to
// that path rather than the site root.
export default defineConfig({
  base: './',
  plugins: [react()],
  build: { outDir: 'dist', emptyOutDir: true },
});
