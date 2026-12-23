import Foundation

struct Request: Decodable {
  let cmd: String
  let ch: Int?
  let id: Int?
  var address: [Int]? {
    if let ch, let id { return [ch, id] }
    return nil
  }
}

final class Hub {
  let io = DispatchQueue(label: "square.v24.usb", qos: .userInitiated)
  private var timer: DispatchSourceTimer?
  private let port = UART()
  private var ready = false
  private var misses = 0
  private var lastPoll = 0.0
  private var previous: Snapshot?
  private var lastError = ""
  var update: ((Snapshot?, String) -> Void)?
  private func publish(_ s: Snapshot?, _ msg: String = "") {
    if previous == s && msg == lastError { return }
    previous = s
    lastError = msg
    DispatchQueue.main.async { self.update?(s, msg) }
  }
  func start() {
    let t = DispatchSource.makeTimerSource(queue: io)
    t.schedule(deadline: .now(), repeating: .milliseconds(330))
    t.setEventHandler { [weak self] in self?.poll() }
    timer = t
    t.resume()
  }
  private func poll() {
    if ready && uptime() - lastPoll < 0.75 { return }
    do {
      if port.fd < 0 {
        try port.openPort()
        misses = 0
      }
      let p = try port.exchange("state", timeout: ready ? 0.65 : 0.38)
      if !p.err.isEmpty {
        ready = false
        publish(nil, p.err)
        return
      }
      ready = true
      misses = 0
      lastPoll = uptime()
      publish(p.state)
    } catch {
      ready = false
      misses += 1
      if misses >= 7 || !String(describing: error).contains("超时") { port.closePort() }
      publish(nil, String(describing: error))
    }
  }
  // No outstanding transactions can survive loss of the port. Only state is retried.
  func execute(_ request: Request, expected: Snapshot? = nil, change: [Int]? = nil) throws -> Packet
  {
    guard ready else { throw Fault("USB 尚未就绪") }
    var cmd = request.cmd
    guard allowedCommand(cmd) else { throw Fault("无效指令") }
    do {
      let fresh = try port.exchange("state", timeout: 1.2)
      publish(fresh.state, fresh.err)
      guard fresh.err.isEmpty, let s = fresh.state else { return fresh }
      if change != nil || !isQuery(cmd) {
        guard request.address == [s.cfg.ch, s.cfg.id] else { throw Fault("地址已改变，请核对 CH / ID") }
        if let expected, expected != s { throw Fault("方屏参数已变化，请核对后再操作") }
        if let pair = change { cmd = try fresh.address(pair[0], pair[1]) }
      }
      if cmd == "state" { return fresh }
      let packet = try port.exchange(cmd, timeout: 6)
      publish(packet.state, packet.state == nil ? packet.err : "")
      lastPoll = uptime()
      return packet
    } catch {
      let msg = String(describing: error)
      if !msg.contains("核对") && !msg.contains("退出") {
        ready = false
        port.closePort()
        publish(nil, msg)
      }
      throw error
    }
  }
}

final class API {
  let hub: Hub
  let token = UUID().uuidString + UUID().uuidString
  let root = FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent(
    "Library/Application Support/SquareLight")
  var lock: Int32 = -1
  init(_ hub: Hub) { self.hub = hub }
  func start() throws {
    try FileManager.default.createDirectory(
      at: root, withIntermediateDirectories: true, attributes: [.posixPermissions: 0o700])
    lock = session_lock(root.appendingPathComponent("owner.lock").path)
    guard lock >= 0 else { throw Fault("控光服务已经运行") }
    let sock = local_listener(18685)
    guard sock >= 0 else { throw Fault("本机端口 18685 已被占用") }
    let file = root.appendingPathComponent("token")
    try Data(token.utf8).write(to: file, options: .atomic)
    try FileManager.default.setAttributes([.posixPermissions: 0o600], ofItemAtPath: file.path)
    DispatchQueue.global(qos: .userInitiated).async {
      let limit = DispatchSemaphore(value: 6)
      while true {
        let fd = local_client(sock)
        if fd < 0 {
          usleep(100000)
          continue
        }
        if limit.wait(timeout: .now()) != .success {
          close(fd)
          continue
        }
        DispatchQueue.global(qos: .userInitiated).async {
          defer {
            close(fd)
            limit.signal()
          }
          self.serve(fd)
        }
      }
    }
  }
  private func serve(_ fd: Int32) {
    func respond(_ status: Int, _ value: String) {
      let h =
        "HTTP/1.1 \(status) \(status==200 ? "OK":"Error")\r\nContent-Type: application/json\r\nContent-Length: \(value.utf8.count)\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n"
      Data((h + value).utf8).withUnsafeBytes { b in
        var i = 0
        while i < b.count {
          let n = send(fd, b.baseAddress!.advanced(by: i), b.count - i, 0)
          if n <= 0 { return }
          i += n
        }
      }
    }
    func fail(_ status: Int, _ msg: String) {
      let json = try? JSONEncoder().encode(["error": msg])
      respond(status, String(decoding: json ?? Data(), as: UTF8.self))
    }
    var bytes = Data()
    var buffer = [UInt8](repeating: 0, count: 2048)
    let end = uptime() + 3
    func readMore() -> Bool {
      if uptime() > end || bytes.count >= 8192 { return false }
      let count = recv(fd, &buffer, 2048, 0)
      if count <= 0 { return false }
      bytes.append(contentsOf: buffer.prefix(count))
      return true
    }
    let split = Data("\r\n\r\n".utf8)
    while bytes.range(of: split) == nil { if !readMore() { return } }
    guard let offset = bytes.range(of: split) else { return }
    let lines = String(decoding: bytes[..<offset.lowerBound], as: UTF8.self).components(
      separatedBy: "\r\n")
    var headers = [String: String]()
    for line in lines.dropFirst() {
      let parts = line.split(separator: ":", maxSplits: 1, omittingEmptySubsequences: false)
      let k = parts[0].lowercased()
      guard parts.count == 2, headers[k] == nil else { return fail(400, "headers") }
      headers[k] = parts[1].trimmingCharacters(in: .whitespaces)
    }
    guard headers["host"] == "127.0.0.1:18685", headers["origin"] == nil,
      headers["transfer-encoding"] == nil, headers["authorization"] == "Bearer " + token
    else { return fail(403, "local access denied") }
    let request: Request
    if lines[0] == "GET /v1/state HTTP/1.1" {
      request = Request(cmd: "state", ch: nil, id: nil)
    } else {
      guard lines[0] == "POST /v1/command HTTP/1.1", headers["content-type"] == "application/json",
        let size = Int(headers["content-length"] ?? ""), (1...2048).contains(size)
      else { return fail(400, "request") }
      while bytes.count - offset.upperBound < size { if !readMore() { return } }
      let body = bytes[offset.upperBound...]
      guard body.count == size, let r = try? JSONDecoder().decode(Request.self, from: body),
        allowedCommand(r.cmd), isQuery(r.cmd) || r.address != nil
      else { return fail(400, "command or address") }
      request = r
    }
    let arrived = uptime()
    do {
      let packet = try hub.io.sync { () throws -> Packet in
        guard uptime() - arrived < 1.5 else { throw Fault("请求已过期，未发送") }
        return try hub.execute(request)
      }
      respond(200, packet.text)
    } catch { fail(409, String(describing: error)) }
  }
}
