# Framing a byte stream

Keep one framer per input stream. Choose the delimiter defined by the sender's
protocol, such as LF or CRLF. The framer returns all complete messages in order
and keeps the unfinished suffix across reads, including a partial delimiter.

```cpp
#include <SharedCppLib2/framing.hpp>
#include <SharedCppLib2/serial.hpp>

// Create once for the lifetime of the connection.
framing::delimiter_framer framer("\r\n");

// Call when polling the open port for input.
for (const auto& message : framing::poll(port, framer)) {
    handle_message(message);
}
```

`poll` reads at most 4096 of the bytes reported by the stream's `available()`.
An empty read leaves the pending frame intact. The delimiter is removed from
each message. Consecutive delimiters yield empty messages. Call `reset()` after
reopening the port or purging its receive queue. An unterminated message stays
buffered until a delimiter arrives or the framer is reset.

For event-driven input, pass each received chunk directly to `framer.push()`.
For a protocol with other framing rules, supply a framer with its own
`push(std::string_view)` method to `framing::poll()`.
