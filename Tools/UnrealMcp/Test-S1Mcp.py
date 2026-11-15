"""Integration checks for the desktop-derived C# client and S1 editor server.
Run with S1 open: python Test-S1Mcp.py
Creates and deletes a uniquely named test actor and material; does not save the level.
"""
from pathlib import Path
import json
import os
import queue
import subprocess
import threading
import urllib.request
import urllib.error
import uuid

ROOT = Path(__file__).resolve().parents[2]
PROJECT = ROOT / 'S1/S1/S1/S1.uproject'
URL = 'http://127.0.0.1:55579/mcp'
TOKEN = (PROJECT.parent / 'Saved/UnrealAgent/token').read_text(encoding='utf-8-sig').strip()

def http_request(payload, token=None):
    headers = {'Content-Type': 'application/json'}
    if token:
        headers['X-Unreal-Agent-Token'] = token
    request = urllib.request.Request(URL, data=json.dumps(payload).encode(), headers=headers)
    with urllib.request.urlopen(request, timeout=20) as response:
        return json.load(response)

payload = {'jsonrpc': '2.0', 'id': 1, 'method': 'initialize', 'params': {}}
try:
    http_request(payload)
    raise AssertionError('Unauthenticated request was accepted')
except urllib.error.HTTPError as error:
    assert error.code in (401, 403), error.code
identity = http_request(payload, TOKEN)['result']
assert Path(identity['projectPath']).resolve() == PROJECT.resolve(), identity
invalid = http_request({'jsonrpc': '2.0', 'id': 2, 'method': 'tools/call', 'params': {
    'name': 'execute_python', 'arguments': {'code': 7, 'purpose': 'invalid type test'}}}, TOKEN)
assert invalid['error']['code'] == -32602, invalid
print('PASS: loopback HTTP authentication, S1 identity, invalid argument rejection', flush=True)

environment = os.environ | {'UE_PROJECT_FILE': str(PROJECT), 'UE_MCP_URL': URL}
process = subprocess.Popen(['dotnet', str(Path(r'C:\Moon\AgentEngine\MoonAgent\tools\UnrealMcp\bin\Release\S1McpClient.dll'))],
    stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
    text=True, encoding='utf-8', env=environment)
responses = queue.Queue()
def read_stdout():
    for line in process.stdout:
        responses.put(json.loads(line))
threading.Thread(target=read_stdout, daemon=True).start()
def send(message):
    process.stdin.write(json.dumps(message, ensure_ascii=False) + '\n')
    process.stdin.flush()
def rpc(request_id, method, params=None):
    send({'jsonrpc': '2.0', 'id': request_id, 'method': method, 'params': params or {}})
    response = responses.get(timeout=150)
    assert response.get('id') == request_id, response
    assert 'error' not in response, response
    return response['result']
def execute(request_id, code):
    return rpc(request_id, 'tools/call', {'name': 'execute_python', 'arguments': {
        'code': code, 'purpose': 'S1 MCP integration verification'}})

try:
    init = rpc('init-1', 'initialize', {'protocolVersion': '2025-03-26', 'capabilities': {},
        'clientInfo': {'name': 's1-integration-check', 'version': '1.0'}})
    send({'jsonrpc': '2.0', 'method': 'notifications/initialized'})
    assert rpc('ping-1', 'ping') == {}
    tools = rpc('list-1', 'tools/list')['tools']
    assert any(tool['name'] == 'execute_python' for tool in tools), tools
    print('PASS: stdio initialization, string IDs, notification handling, ping, tool discovery', flush=True)

    result = execute(10, "import unreal\nprint('S1_MCP_OK 한글 ' + unreal.Paths.get_project_file_path())")
    assert not result.get('isError'), result
    assert 'S1_MCP_OK 한글' in result['content'][0]['text'], result
    print('PASS: C# client -> HTTP MCP -> PythonScriptPlugin, UTF-8 output', flush=True)

    error = execute(11, "raise RuntimeError('S1_EXPECTED_FAILURE')")
    assert error.get('isError') and 'S1_EXPECTED_FAILURE' in str(error), error
    assert not execute(12, "print('ALIVE_AFTER_ERROR')").get('isError')
    print('PASS: Python failure is returned as tool error; subsequent requests succeed', flush=True)

    label = 'McpSmoke_' + uuid.uuid4().hex
    code = f'''import unreal
subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
actor = subsystem.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(10,20,30))
assert actor is not None
try:
    actor.set_actor_label('{label}')
    actor.set_actor_location(unreal.Vector(40,50,60), False, False)
    assert abs(actor.get_actor_location().x - 40) < 0.01
    print('ACTOR_CREATED_MOVED ' + actor.get_actor_label())
finally:
    assert subsystem.destroy_actor(actor)
print('ACTOR_REMOVED')
'''
    result = execute(13, code)
    assert not result.get('isError') and 'ACTOR_REMOVED' in str(result), result
    print('PASS: test actor creation, move, deletion (level not saved)', flush=True)

    asset_name = 'McpSmoke_' + uuid.uuid4().hex
    code = f'''import unreal
path = '/Game/{asset_name}'
tools = unreal.AssetToolsHelpers.get_asset_tools()
asset = tools.create_asset('{asset_name}', '/Game', unreal.Material, unreal.MaterialFactoryNew())
assert asset is not None
try:
    assert unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    assert unreal.EditorAssetLibrary.does_asset_exist(path)
    assert unreal.EditorAssetLibrary.load_asset(path) is not None
    print('ASSET_SAVED_LOADED')
finally:
    assert unreal.EditorAssetLibrary.delete_asset(path)
assert not unreal.EditorAssetLibrary.does_asset_exist(path)
print('ASSET_REMOVED')
'''
    result = execute(14, code)
    assert not result.get('isError') and 'ASSET_REMOVED' in str(result), result
    print('PASS: temporary material creation, save, load, deletion', flush=True)
finally:
    process.stdin.close()
    try:
        process.wait(timeout=5)
    except subprocess.TimeoutExpired:
        process.terminate()
        process.wait(timeout=5)
    if process.returncode != 0:
        print(process.stderr.read())

# Keep discovery available offline; never execute against a different project.
for name, overrides in [
    ('offline editor', {'UE_MCP_URL': 'http://127.0.0.1:55578/mcp'}),
    ('wrong project', {'UE_PROJECT_FILE': str(PROJECT.with_name('Other.uproject'))})
]:
    requests = [
        {'jsonrpc': '2.0', 'id': 1, 'method': 'initialize', 'params': {'protocolVersion': '2025-03-26'}},
        {'jsonrpc': '2.0', 'id': 2, 'method': 'tools/list'},
        {'jsonrpc': '2.0', 'id': 3, 'method': 'tools/call', 'params': {'name': 'execute_python',
            'arguments': {'code': "raise RuntimeError('MUST_NOT_EXECUTE')", 'purpose': 'negative test'}}}
    ]
    checked = subprocess.run(['dotnet', str(Path(r'C:\Moon\AgentEngine\MoonAgent\tools\UnrealMcp\bin\Release\S1McpClient.dll'))],
        input='\n'.join(json.dumps(r) for r in requests) + '\n', capture_output=True,
        text=True, encoding='utf-8', env=environment | overrides, timeout=20, check=True)
    replies = [json.loads(line) for line in checked.stdout.splitlines()]
    assert replies[1]['result']['tools'][0]['name'] == 'execute_python', replies
    assert replies[2]['result']['isError'], replies
    assert 'MUST_NOT_EXECUTE' not in str(replies), replies
    print(f'PASS: {name} refuses execution and preserves tool discovery', flush=True)
