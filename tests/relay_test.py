"""Socket.IO and OPC UA loopback test. No board required."""

import asyncio
import logging
from pathlib import Path
import sys

from aiohttp import web
from asyncua import Client
import socketio

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "relay"))
from gateway_relay import Relay

logging.basicConfig(level=logging.ERROR)


async def verify(f, expected):
    got = asyncio.Queue()
    sio = socketio.AsyncServer(async_mode="aiohttp")
    app = web.Application()
    sio.attach(app)

    @sio.on("telemetry")
    async def handler(sid, data):
        await got.put(data)

    runner = web.AppRunner(app)
    await runner.setup()
    await web.TCPSite(runner, "127.0.0.1", 15120).start()
    relay = Relay("127.0.0.1")
    try:
        assert await relay.update(f)
        assert not await relay.update(f)
        assert (await asyncio.wait_for(got.get(), 5))["data"] == expected
        print("Socket.IO OK", flush=True)
        async with Client("opc.tcp://127.0.0.1:14840/dbi/") as client:
            ns = await client.get_namespace_index("urn:dbi:gateway")
            for k, v in expected.items():
                node = client.get_node_from_string(f"ns={ns};s=PLC01.{k}")
                value = await node.read_data_value(raise_on_bad_status=False)
                if v is None:
                    assert value.StatusCode.is_bad()
                else:
                    assert value.Value.Value == v
            print("OPC UA OK", flush=True)
    finally:
        await relay.close()
        await runner.cleanup()


if __name__ == "__main__":
    data = {"label": "Máy 01", "code":"18446744073709551615","temp": 125, "speed": 12.5, "signed": -2, "run": 1, "fault": None}
    feed = dict(
        message=dict(device="PLC01", cycle=1, uptime_ms=10, data=data),
        strings=["label","code"],group="data",
        event="telemetry",
        url="http://127.0.0.1:15120",
        port=14840,
        format=0,
    )
    asyncio.run(verify(feed, data))
