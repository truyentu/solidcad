import { defineConfig } from 'vitest/config';

export default defineConfig({
  test: {
    include: ['tests/unit/**/*.test.ts'],
    environment: 'node',
    testTimeout: 30000,
    // Prevent concurrent multi-WASM OCCT + tubecad_worker CPU oversubscription on timing benchmarks (mirrors CTest RESOURCE_LOCK).
    fileParallelism: false,
  },
});
