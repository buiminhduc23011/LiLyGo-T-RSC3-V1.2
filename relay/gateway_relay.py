"""Read one DBI.Gateway feed and expose read-only OPC UA / Socket.IO on the LAN."""

import argparse
import asyncio
import getpass
import ipaddress
import logging
import os
import time
from urllib.parse import urlparse

import aiohttp
import socketio
from asyncua import Server, ua


class Relay:
    def __init__(self, bind):
        self.bind = bind
        self.server = None
        self.socket = None
        self.nodes = {}
        self.schema = self.last = None

    async def close(self):
        if self.socket:
            await self.socket.disconnect()
            self.socket = None
        if self.server:
            await self.server.stop()
            self.server = None
        self.nodes.clear()
        self.schema = self.last = None

    async def configure(self, feed):
        msg = feed["message"]
        tags = msg[feed["group"]]
        strings = set(feed.get("strings", []))
        schema = (feed["url"], feed["port"], msg["device"], tuple(tags), frozenset(strings))
        if schema == self.schema:
            return
        await self.close()
        if feed["port"]:
            server = Server()
            await server.init()
            endpoint = f"opc.tcp://{self.bind}:{feed['port']}/dbi/"
            server.set_endpoint(endpoint)
            server.set_security_policy([ua.SecurityPolicyType.NoSecurity])
            server.set_identity_tokens([ua.AnonymousIdentityToken])
            ns = await server.register_namespace("urn:dbi:gateway")
            folder = await server.nodes.objects.add_object(ns, msg["device"])
            for key in tags:
                ident = ua.NodeId(msg["device"] + "." + key, ns)
                self.nodes[key] = await folder.add_variable_with_id(
                    ident,
                    ua.QualifiedName(key, ns),
                    ua.Variant("", ua.VariantType.String)
                    if key in strings else ua.Variant(0.0, ua.VariantType.Double),
                )
            await self.invalidate()
            await server.start()
            self.server = server
            logging.info("OPC UA %s (ns=%d)", endpoint, ns)
        self.schema = schema

    async def invalidate(self):
        for node in self.nodes.values():
            await node.write_data_value(
                ua.DataValue(
                    ua.Variant(None, ua.VariantType.Null),
                    ua.StatusCode(ua.StatusCodes.BadNoCommunication),
                )
            )

    async def update(self, feed):
        await self.configure(feed)
        msg = feed["message"]
        identity = msg["cycle"], msg["uptime_ms"]
        if identity == self.last or not msg["cycle"]:
            return False
        values = msg[feed["group"]]
        for key, node in self.nodes.items():
            if values[key] is None:
                await node.write_data_value(
                    ua.DataValue(
                        ua.Variant(None, ua.VariantType.Null),
                        ua.StatusCode(ua.StatusCodes.BadNoCommunication),
                    )
                )
            elif isinstance(values[key], str):
                await node.write_value(values[key], ua.VariantType.String)
            else:
                await node.write_value(float(values[key]), ua.VariantType.Double)
        if feed["url"]:
            url = urlparse(feed["url"])
            if url.scheme not in ("http", "https") or not url.hostname or url.username:
                raise ValueError("Invalid Socket.IO endpoint")
            if not self.socket or not self.socket.connected:
                if self.socket:
                    await self.socket.disconnect()
                self.socket = socketio.AsyncClient(reconnection=False)
                await self.socket.connect(feed["url"], wait_timeout=3)
            payload = (
                values
                if feed["format"] == 2
                else {feed["group"]: values} if feed["format"] == 1 else msg
            )
            await self.socket.emit(feed["event"], payload)
        self.last = identity
        return True


async def run(host, token, bind):
    relay = Relay(bind)
    timeout = aiohttp.ClientTimeout(total=5)
    changed = time.monotonic()
    last = None
    try:
        async with aiohttp.ClientSession(timeout=timeout) as session:
            while True:
                delay = 2
                try:
                    async with session.get(
                        f"http://{host}/feed",
                        headers={"X-DBI-Feed": token},
                        allow_redirects=False,
                    ) as response:
                        if response.status == 403:
                            await relay.close()
                        response.raise_for_status()
                        feed = await response.json()
                    msg = feed["message"]
                    ident = msg["cycle"], msg["uptime_ms"]
                    if last != ident:
                        changed = time.monotonic()
                        last = ident
                    interval = feed["interval"] / 1000
                    delay = min(2, max(0.25, interval / 2))
                    if time.monotonic() - changed > max(interval * 3, 10):
                        await relay.invalidate()
                        logging.warning("PLC sample is stale")
                    else:
                        try:
                            await relay.update(feed)
                        except socketio.exceptions.SocketIOError:
                            logging.warning("Socket.IO unavailable")
                            delay = 2
                except Exception as exc:
                    logging.warning(
                        "Feed / output unavailable (%s)", type(exc).__name__
                    )
                    await relay.invalidate()
                await asyncio.sleep(delay)
    finally:
        await relay.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("gateway", type=ipaddress.IPv4Address)
    parser.add_argument("--bind", type=ipaddress.IPv4Address, default="127.0.0.1")
    args = parser.parse_args()
    logging.basicConfig(level=logging.INFO)
    logging.getLogger("asyncua").setLevel(logging.WARNING)
    secret = os.getenv("DBI_FEED_TOKEN") or getpass.getpass("DBI feed token: ")
    asyncio.run(run(args.gateway, secret, args.bind))
