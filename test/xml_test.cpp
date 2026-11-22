#include <iostream>
#include <string>

#include <xml.hpp>

namespace xml = scl2::xml;

static int failed = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { std::cerr << "[FAIL] " << msg << std::endl; ++failed; } \
    else { std::cout << "[PASS] " << msg << std::endl; } \
} while(0)

int main() {
    // ─── Build a simple XML document ─────────────────────────────────
    {
        xml::document doc;
        xml::node root;
        root.setName("root");

        xml::node child;
        child.setName("child");
        child.setTextContent("Hello, XML!");
        child.setAttribute("id", "42");

        root.addChildNode(std::move(child));
        doc.setRootNode(root);

        std::string serialized = doc.serialize();
        CHECK(!serialized.empty(), "Serialize produces output");

        // Parse it back
        std::cout << "SERIALIZED: [" << serialized << "]" << std::endl;
        xml::document parsed;
        parsed.deserialize(serialized);
        CHECK(parsed.hasChildren(), "Parsed doc has children");
        CHECK(parsed.getRootNode().getName().local_name == "root", "Root name is 'root'");

        auto& children = parsed.getChildNodes();
        CHECK(children.size() == 1, "Root has 1 child");
        CHECK(children[0].getName().local_name == "child", "Child name is 'child'");
        CHECK(children[0].getTextContent() == "Hello, XML!", "Child text content matches");
        CHECK(children[0].getAttribute("id") == "42", "Child attribute id=42");
    }

    // ─── Parse a more complex XML string directly ────────────────────
    {
        std::string xml_str = R"(<?xml version="1.0"?>
<library>
    <book id="1">
        <title>Modern C++</title>
        <author>John Doe</author>
    </book>
    <book id="2">
        <title>Data Structures</title>
        <author>Jane Smith</author>
    </book>
</library>)";

        xml::document doc;
        doc.deserialize(xml_str);
        CHECK(doc.hasChildren(), "Library doc has children");

        auto& root = doc.getRootNode();
        CHECK(root.getName().local_name == "library", "Root is 'library'");

        auto& books = root.getChildNodes();
        CHECK(books.size() == 2, "Two books");

        CHECK(books[0].getName().local_name == "book", "First book");
        CHECK(books[0].getAttribute("id") == "1", "Book id=1");

        auto& book1_children = books[0].getChildNodes();
        CHECK(book1_children.size() == 2, "Book 1 has 2 children");
        CHECK(book1_children[0].getName().local_name == "title", "Book 1 title");
        CHECK(book1_children[0].getTextContent() == "Modern C++", "Book 1 title text");
        CHECK(book1_children[1].getName().local_name == "author", "Book 1 author");
        CHECK(book1_children[1].getTextContent() == "John Doe", "Book 1 author text");

        CHECK(books[1].getName().local_name == "book", "Second book");
        CHECK(books[1].getAttribute("id") == "2", "Book id=2");
    }

    // ─── Serialize and re-parse round-trip ───────────────────────────
    {
        std::string xml_str = R"(<data><item key="val">text</item><empty/><note>hello</note></data>)";

        xml::document doc;
        doc.deserialize(xml_str);

        std::string serialized = doc.serialize();
        CHECK(!serialized.empty(), "Round-trip serialize");

        xml::document doc2;
        doc2.deserialize(serialized);

        auto& root = doc2.getRootNode();
        CHECK(root.getName().local_name == "data", "RT root is 'data'");
        CHECK(root.getChildNodes().size() == 3, "RT 3 children");
        CHECK(root.getChildNodes()[0].getName().local_name == "item", "RT first child");
        CHECK(root.getChildNodes()[0].getAttribute("key") == "val", "RT attr key=val");
        CHECK(root.getChildNodes()[1].getName().local_name == "empty", "RT empty tag");
    }

    // ─── Attributes with special characters ──────────────────────────
    {
        xml::document doc;
        xml::node n;
        n.setName("test");
        n.setAttribute("msg", "hello & world <xml>");
        doc.setRootNode(n);

        std::string s = doc.serialize();
        CHECK(s.find("&amp;") != std::string::npos, "Ampersand escaped");
        CHECK(s.find("&lt;") != std::string::npos, "Less-than escaped");

        xml::document doc2;
        doc2.deserialize(s);
        CHECK(doc2.getRootNode().getAttribute("msg") == "hello & world <xml>", "Attr round-trip");
    }

    // ─── Namespace support ───────────────────────────────────────────
    {
        xml::qualified_name qn("ns:element");
        CHECK(qn.prefix.has_value(), "Has prefix");
        CHECK(qn.prefix.value() == "ns", "Prefix is 'ns'");
        CHECK(qn.local_name == "element", "Local name is 'element'");
    }

    // ─── Comment support ────────────────────────────────────────────
    {
        // Test create_comment
        xml::node c = xml::node::create_comment("this is a comment");
        CHECK(c.is_comment(), "Comment node is comment");
        CHECK(c.getTextContent() == "this is a comment", "Comment text content");
        std::string s = c.serialize();
        CHECK(s == "<!--this is a comment-->", "Comment serialization");

        // Test create_text
        xml::node t = xml::node::create_text("plain text");
        CHECK(t.is_text(), "Text node is text");
        CHECK(t.getTextContent() == "plain text", "Text text content");

        // Test parsing XML with comments
        std::string xml_str = R"(<root>
    <!-- comment here -->
    <item id="1">first</item>
    <!-- another comment -->
    <item id="2">second</item>
</root>)";

        xml::document doc;
        doc.deserialize(xml_str);
        CHECK(doc.hasChildren(), "Doc with comments has children");
        auto& root = doc.getRootNode();
        CHECK(root.getName().local_name == "root", "Comment doc root is 'root'");

        auto& children = root.getChildNodes();
        CHECK(children.size() == 4, "Root has 4 children (2 comments + 2 items)");

        CHECK(children[0].is_comment(), "First child is comment");
        CHECK(children[0].getTextContent() == " comment here ", "First comment text");

        CHECK(children[1].is_element(), "Second child is element");
        CHECK(children[1].getName().local_name == "item", "Second child is <item>");
        CHECK(children[1].getAttribute("id") == "1", "First item id=1");

        CHECK(children[2].is_comment(), "Third child is comment");
        CHECK(children[2].getTextContent() == " another comment ", "Second comment text");

        CHECK(children[3].is_element(), "Fourth child is element");
        CHECK(children[3].getName().local_name == "item", "Fourth child is <item>");
        CHECK(children[3].getAttribute("id") == "2", "Second item id=2");
    }

    // ─── Comment round-trip ──────────────────────────────────────────
    {
        xml::document doc;
        xml::node root;
        root.setName("root");
        root.addChildNode(xml::node::create_comment(" round trip "));

        xml::node child;
        child.setName("child");
        child.setTextContent("data");
        root.addChildNode(std::move(child));

        doc.setRootNode(root);

        std::string s = doc.serialize();
        CHECK(s.find("<!-- round trip -->") != std::string::npos, "Round-trip comment serialized");

        xml::document doc2;
        doc2.deserialize(s);
        CHECK(doc2.hasChildren(), "Round-trip doc has children");
        auto& children = doc2.getRootNode().getChildNodes();
        CHECK(children.size() == 2, "Round-trip 2 children");
        CHECK(children[0].is_comment(), "Round-trip first child is comment");
        CHECK(children[0].getTextContent() == " round trip ", "Round-trip comment text");
        CHECK(children[1].is_element(), "Round-trip second child is element");
    }

    // ─── elements() generator skips comments ─────────────────────────
    {
        xml::node root;
        root.setName("root");
        root.addChildNode(xml::node::create_comment("skip me"));
        xml::node child;
        child.setName("child");
        root.addChildNode(std::move(child));

        int count = 0;
        for ([[maybe_unused]] const auto& e : root.elements()) {
            ++count;
        }
        CHECK(count == 1, "elements() skips comments (count=1)");
    }

    // ─── Processing Instruction support ──────────────────────────────
    {
        xml::node pi = xml::node::create_processing_instruction("xml-stylesheet", R"(type="text/xsl" href="style.xsl")");
        CHECK(pi.is_processing_instruction(), "PI node is PI");
        CHECK(pi.pi_target() == "xml-stylesheet", "PI target");
        CHECK(pi.pi_data() == R"(type="text/xsl" href="style.xsl")", "PI data");

        std::string s = pi.serialize();
        CHECK(s == R"(<?xml-stylesheet type="text/xsl" href="style.xsl"?>)", "PI serialization");

        // Parse XML with PI in children
        std::string xml_str = R"(<root>
    <?myapp process="yes"?>
    <child>data</child>
</root>)";
        xml::document doc;
        doc.deserialize(xml_str);
        CHECK(doc.hasChildren(), "Doc with PI has children");
        auto& root = doc.getRootNode();
        auto& children = root.getChildNodes();
        CHECK(children.size() == 2, "Root has 2 children (PI + element)");
        CHECK(children[0].is_processing_instruction(), "First child is PI");
        CHECK(children[0].pi_target() == "myapp", "PI target = myapp");
        CHECK(children[0].pi_data() == R"(process="yes")", "PI data");
        CHECK(children[1].is_element(), "Second child is element");
    }

    // ─── CDATA support ──────────────────────────────────────────────
    {
        // Parse XML with CDATA
        std::string xml_str = R"(<root><![CDATA[if (x < 10 && y > 20) { print("hello"); }]]></root>)";
        xml::document doc;
        doc.deserialize(xml_str);
        CHECK(doc.hasChildren(), "Doc with CDATA has children");
        auto& root = doc.getRootNode();
        CHECK(root.hasChildren(), "CDATA root has children (text node)");
        CHECK(root.getChildNodes().size() == 1, "CDATA root has 1 child");
        CHECK(root.getChildNodes()[0].is_text(), "CDATA child is text node");
        CHECK(root.getChildNodes()[0].getTextContent() == R"(if (x < 10 && y > 20) { print("hello"); })", "CDATA text content preserved");

        // Serialize and re-parse (CDATA becomes escaped text, which is semantically equivalent)
        std::string s = doc.serialize();
        CHECK(s.find("&lt;") != std::string::npos, "CDATA serialized with escaping");

        xml::document doc2;
        doc2.deserialize(s);
        // After round-trip, CDATA becomes regular escaped text → stored as text_content
        CHECK(doc2.getRootNode().getTextContent() == R"(if (x < 10 && y > 20) { print("hello"); })", "CDATA round-trip");
    }

    // ─── xml:space support ──────────────────────────────────────────
    {
        // Test 1: Default behavior trims whitespace
        std::string xml_str = R"(<root>   hello   </root>)";
        xml::document doc;
        doc.deserialize(xml_str);
        CHECK(doc.getRootNode().getTextContent() == "hello", "Default: text trimmed");

        // Test 2: xml:space="preserve" keeps whitespace
        xml_str = R"(<root xml:space="preserve">   hello   </root>)";
        doc.deserialize(xml_str);
        CHECK(doc.getRootNode().getTextContent() == "   hello   ", "Preserve: text kept as-is");

        // Test 3: xml:space is inherited
        xml_str = R"(<outer xml:space="preserve"><inner>   spaced   </inner></outer>)";
        doc.deserialize(xml_str);
        CHECK(doc.getRootNode().getChildNodes()[0].getTextContent() == "   spaced   ", "Preserve inherited");

        // Test 4: override preserve with default
        xml_str = R"(<outer xml:space="preserve"><inner xml:space="default">   trimmed   </inner></outer>)";
        doc.deserialize(xml_str);
        CHECK(doc.getRootNode().getChildNodes()[0].getTextContent() == "trimmed", "Preserve overridden by default");
    }

    // ─── processing_instructions() generator ─────────────────────────
    {
        xml::node root;
        root.setName("root");
        root.addChildNode(xml::node::create_processing_instruction("a", "1"));
        xml::node child;
        child.setName("child");
        root.addChildNode(std::move(child));
        root.addChildNode(xml::node::create_processing_instruction("b", "2"));

        int count = 0;
        for ([[maybe_unused]] const auto& pi : root.processing_instructions()) {
            ++count;
        }
        CHECK(count == 2, "processing_instructions() yields 2 PIs");
    }

    return failed == 0 ? 0 : 1;
}
