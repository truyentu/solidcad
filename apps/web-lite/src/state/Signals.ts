// apps/web-lite/src/state/Signals.ts
// Lightweight Zero-GC Reactive Signal Primitive (0 Virtual-DOM overhead, <= 450 lines).

type Listener<T> = (val: T) => void;

let batchDepth = 0;
const pendingNotifications = new Set<() => void>();

export function batchUpdates(fn: () => void): void {
  batchDepth++;
  try {
    fn();
  } finally {
    batchDepth--;
    if (batchDepth === 0) {
      const copy = Array.from(pendingNotifications);
      pendingNotifications.clear();
      for (const notify of copy) {
        notify();
      }
    }
  }
}

export class Signal<T> {
  private val: T;
  private readonly listeners = new Set<Listener<T>>();

  constructor(initialValue: T) {
    this.val = initialValue;
  }

  get value(): T {
    return this.val;
  }

  set value(next: T) {
    if (Object.is(this.val, next)) return;
    this.val = next;
    this.emit();
  }

  update(mutator: (prev: T) => T): void {
    this.value = mutator(this.val);
  }

  emit(): void {
    const dispatch = () => {
      for (const l of this.listeners) {
        l(this.val);
      }
    };
    if (batchDepth > 0) {
      pendingNotifications.add(dispatch);
    } else {
      dispatch();
    }
  }

  subscribe(listener: Listener<T>, runImmediately = false): () => void {
    this.listeners.add(listener);
    if (runImmediately) {
      listener(this.val);
    }
    return () => {
      this.listeners.delete(listener);
    };
  }
}
