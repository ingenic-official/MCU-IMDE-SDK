import asyncio

VERSION = 'V1'
PERIOD_MS = 1000


async def run(ctx):
    def close():
        print(ctx.app_id, VERSION, 'closed')

    ctx.on_exit(close)
    count = 0
    ctx.ready()
    while True:
        count += 1
        print(ctx.app_id, VERSION, count)
        await asyncio.sleep_ms(PERIOD_MS)
