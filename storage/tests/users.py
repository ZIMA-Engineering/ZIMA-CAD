"""Exercise the embedded admin UI with a disposable loopback server and Playwright."""

import os
from pathlib import Path
import secrets
import socket
import subprocess
import sys
import tempfile
import time
import urllib.request

from playwright.sync_api import sync_playwright


def check_users(page, password):
    page.fill("#loginName", "admin")
    page.fill("#loginPass", password)
    page.click("#login button")
    page.click("#admin")
    page.wait_for_selector("#users tr")
    assert not page.is_visible("#pair")
    assert not page.is_visible("#accountDetail")

    def select(name):
        page.locator("#users").get_by_role("button", name=name, exact=True).click()
        assert page.inner_text("#accountName") == name

    for name in ("Customer A", "Customer B"):
        page.click("#addUser")
        page.fill("#username", name)
        page.check("#generate")
        page.click("#save")
        page.wait_for_selector("#passwordOutput #secret")
        assert page.inner_text("#accountName") == name
        assert page.input_value("#secret")
        assert page.input_value("#secret") not in page.inner_text("#users")

    select("Customer A")
    assert not page.input_value("#secret")
    page.click("#disable")
    page.wait_for_selector("#users .selected .disabled")
    page.fill("#userFilter", "customer b")
    assert page.locator("#users tr").count() == 1
    assert not page.is_visible("#accountDetail")
    select("Customer B")
    assert page.is_visible("#users .selected .enabled")
    page.fill("#userFilter", "")
    select("admin")
    assert not page.is_visible("#actions")
    assert not page.is_visible("#rights")
    page.click("#pairTab")
    assert page.is_visible("#pair") and not page.is_visible("#users")
    page.click("#close")
    page.click("#logout")
    page.wait_for_selector("#login")
    assert not page.inner_text("#users")


def run(binary, home):
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        address = "127.0.0.1:" + str(sock.getsockname()[1])
    env = dict(os.environ, STORAGE_ADDR=address, STORAGE_HOME=home, STORAGE_LOCAL_HTTP="1")
    password = secrets.token_urlsafe(24)
    subprocess.run([binary, "init"], env=env, input=password.encode(), check=True)
    server = subprocess.Popen([binary], env=env)
    try:
        url = "http://" + address + "/?lang=en"
        for _ in range(50):
            try:
                with urllib.request.urlopen(url, timeout=1):
                    break
            except OSError:
                if server.poll() is not None:
                    raise
                time.sleep(0.1)
        with sync_playwright() as pw:
            browser = pw.chromium.launch(channel=os.getenv("BROWSER_CHANNEL"))
            page = browser.new_page()
            page.goto(url)
            check_users(page, password)
            browser.close()
    finally:
        if server.poll() is None:
            server.terminate()
        server.wait(timeout=5)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as home:
        run(str(Path(sys.argv[1]).resolve()), home)
