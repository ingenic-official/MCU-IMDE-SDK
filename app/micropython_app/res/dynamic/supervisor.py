"""One VM, cooperative single-file jobs. Private imports/child tasks are unsupported."""
import sys
import mpctl

sys.path.insert(0, mpctl.config()[0].rsplit('/', 1)[0])
import asyncio
import gc
import time


class Context:
    def __init__(self, app_id, record):
        self.app_id = app_id
        self.record = record
        self.closers = []

    def ready(self):
        if not self.record['stop_requested']:
            self.record['state'] = 'RUNNING'
            mpctl.report(0, self.app_id, 'RUNNING')

    def on_exit(self, callback):
        if not callable(callback):
            raise TypeError('cleanup must be callable')
        self.closers.append(callback)

    def close(self):
        failed = []
        while self.closers:
            callback = self.closers.pop()
            try:
                result = callback()
                if hasattr(result, 'send'):
                    raise TypeError('on_exit requires synchronous cleanup')
            except BaseException as exc:
                failed.append(callback)
                self.record['error'] = str(exc)
                print(self.app_id, 'cleanup failed:', exc)
                sys.print_exception(exc)
        self.closers = failed
        return not failed


class ScriptManager:
    def __init__(self, poll_ms, stop_ms, limit):
        self.jobs = {}
        self.busy = set()
        self.poll_ms = poll_ms
        self.stop_ms = stop_ms
        self.limit = limit

    def state(self, app_id, record, state):
        record['state'] = state
        mpctl.report(0, app_id, state, record['error'])

    async def _run(self, app_id, record):
        record['entered'] = True
        state = 'EXITED'
        try:
            await record['namespace']['run'](record['context'])
        except asyncio.CancelledError:
            state = 'START_TIMEOUT' if record['startup_timeout'] else 'STOPPED'
        except BaseException as exc:
            state = 'FAILED'
            record['error'] = str(exc)
            print(app_id, 'failed:', exc)
            sys.print_exception(exc)
        finally:
            record['clean'] = record['context'].close()
            record['done'] = True
            self.state(app_id, record, state if record['clean'] else 'CLEANUP_FAILED')

    def start(self, app_id, namespace):
        if app_id in self.jobs:
            raise RuntimeError('app already exists')
        if len(self.jobs) >= self.limit:
            raise RuntimeError('app limit reached')
        record = {
            'namespace': namespace, 'state': 'STARTING', 'error': '',
            'entered': False, 'done': False, 'clean': False,
            'stop_requested': False, 'startup_timeout': False,
            'started': time.ticks_ms(), 'stop_started': None,
        }
        record['context'] = Context(app_id, record)
        self.jobs[app_id] = record
        try:
            record['task'] = asyncio.create_task(self._run(app_id, record))
        except BaseException:
            del self.jobs[app_id]
            raise
        self.state(app_id, record, 'STARTING')

    def cancel(self, app_id, record):
        if not record['done'] and not record['stop_requested']:
            record['stop_requested'] = True
            record['stop_started'] = time.ticks_ms()
            self.state(app_id, record, 'STOPPING')
            record['task'].cancel()

    async def stop(self, app_id):
        record = self.jobs.get(app_id)
        if record is None:
            return True
        # Let the wrapper enter its try/finally before delivering cancellation.
        if not record['entered']:
            await asyncio.sleep_ms(0)
        self.cancel(app_id, record)
        while not record['done']:
            if time.ticks_diff(time.ticks_ms(), record['stop_started']) >= self.stop_ms:
                self.state(app_id, record, 'STOP_TIMEOUT')
                return False
            await asyncio.sleep_ms(self.poll_ms)
        if not record['clean']:
            return False
        del self.jobs[app_id]
        return True

    async def handle(self, command):
        request_id, operation, app_id, path = command
        try:
            if operation == 'STOP':
                ok = await self.stop(app_id)
                result = 'STOPPED' if ok else 'STOP_FAILED'
            elif operation in ('START', 'REPLACE'):
                if operation == 'START' and app_id in self.jobs:
                    raise RuntimeError('app already exists')
                if app_id not in self.jobs and len(self.jobs) >= self.limit:
                    raise RuntimeError('app limit reached')
                namespace = mpctl.load(path, app_id)
                if not callable(namespace.get('run')):
                    raise ValueError('script must define async run(ctx)')
                if operation == 'REPLACE' and not await self.stop(app_id):
                    result = 'REPLACE_FAILED'
                else:
                    self.start(app_id, namespace)
                    result = 'SCHEDULED'
            else:
                raise ValueError('unsupported operation')
            mpctl.report(request_id, app_id, result)
        except BaseException as exc:
            print(app_id, 'command failed:', exc)
            sys.print_exception(exc)
            mpctl.report(request_id, app_id, 'FAILED', str(exc))
        finally:
            self.busy.discard(app_id)

    def dispatch(self, command):
        request_id, operation, app_id, path = command
        if app_id in self.busy or len(self.busy) >= self.limit:
            mpctl.report(request_id, app_id, 'BUSY')
            return
        self.busy.add(app_id)
        try:
            asyncio.create_task(self.handle(command))
        except BaseException:
            self.busy.discard(app_id)
            raise

    def poll(self):
        now = time.ticks_ms()
        for app_id in tuple(self.jobs):
            record = self.jobs[app_id]
            if record['done']:
                if record['clean'] and app_id not in self.busy:
                    del self.jobs[app_id]
            elif record['entered'] and record['state'] == 'STARTING' and time.ticks_diff(
                    now, record['started']) >= self.stop_ms:
                record['startup_timeout'] = True
                record['error'] = 'startup timeout'
                self.cancel(app_id, record)
            elif record['stop_requested'] and record['state'] != 'STOP_TIMEOUT' and time.ticks_diff(
                    now, record['stop_started']) >= self.stop_ms:
                self.state(app_id, record, 'STOP_TIMEOUT')


async def supervisor():
    root, poll_ms, stop_ms, limit = mpctl.config()
    manager = ScriptManager(poll_ms, stop_ms, limit)
    print('supervisor: root=', root, 'max_apps=', limit)
    mpctl.report(0, '', 'READY')
    ticks = 0
    try:
        while True:
            manager.poll()
            command = mpctl.recv()
            if command is not None:
                manager.dispatch(command)
            ticks += 1
            if ticks == 100:
                gc.collect()
                ticks = 0
            await asyncio.sleep_ms(poll_ms)
    finally:
        mpctl.report(0, '', 'EXITED')


if __name__ == '__main__':
    asyncio.run(supervisor())
