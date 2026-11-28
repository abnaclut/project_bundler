// Minimal JSON reader (objects, arrays, strings, numbers, bools, null).
// Lenient extras for config files: // and /* */ comments and trailing commas.
#pragma once

#include <cstdint>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace json
{

  class ParseError : public std::runtime_error
  {
  public:
    using std::runtime_error::runtime_error;
  };

  struct Value
  {
    enum class Type
    {
      Null,
      Bool,
      Number,
      String,
      Array,
      Object
    };

    Type                     type    = Type::Null;
    bool                     boolean = false;
    double                   number  = 0.0;
    std::string              string;
    std::vector<Value>       array;
    std::vector<std::string> keys;    // object keys, in file order
    std::vector<Value>       members; // object values, parallel to keys

    const Value* find(std::string_view key) const
    {
      for (std::size_t i = 0; i < keys.size(); ++i)
      {
        if (keys[i] == key)
          return &members[i];
      }
      return nullptr;
    }
  };

  class Parser
  {
  public:
    explicit Parser(std::string_view text) : text_(text) {}

    Value parse()
    {
      skip();
      Value v = value(0);
      skip();
      if (pos_ != text_.size())
        fail("unexpected content after the JSON value");
      return v;
    }

  private:
    std::string_view text_;
    std::size_t      pos_ = 0;

    [[noreturn]] void fail(const std::string& message) const
    {
      std::size_t line = 1, col = 1;
      for (std::size_t i = 0; i < pos_ && i < text_.size(); ++i)
      {
        if (text_[i] == '\n')
        {
          ++line;
          col = 1;
        }
        else
        {
          ++col;
        }
      }
      throw ParseError("JSON error at line " + std::to_string(line) + ", column " + std::to_string(col) + ": " +
                       message);
    }

    bool eof() const { return pos_ >= text_.size(); }
    char peek() const { return eof() ? '\0' : text_[pos_]; }

    void skip()
    {
      while (!eof())
      {
        char c = text_[pos_];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r')
        {
          ++pos_;
        }
        else if (c == '/' && pos_ + 1 < text_.size() && text_[pos_ + 1] == '/')
        {
          while (!eof() && text_[pos_] != '\n')
            ++pos_;
        }
        else if (c == '/' && pos_ + 1 < text_.size() && text_[pos_ + 1] == '*')
        {
          std::size_t end = text_.find("*/", pos_ + 2);
          if (end == std::string_view::npos)
            fail("unterminated comment");
          pos_ = end + 2;
        }
        else
        {
          break;
        }
      }
    }

    void expect(char c)
    {
      if (peek() != c)
        fail(std::string("expected '") + c + "'");
      ++pos_;
    }

    Value value(int depth)
    {
      if (depth > 64)
        fail("nesting too deep");
      switch (peek())
      {
      case '{':
        return object(depth);
      case '[':
        return array(depth);
      case '"':
        {
          Value v;
          v.type   = Value::Type::String;
          v.string = string();
          return v;
        }
      case 't':
        return literal("true", true);
      case 'f':
        return literal("false", false);
      case 'n':
        return literal("null");
      default:
        return number();
      }
    }

    Value literal(std::string_view word, bool flag = false)
    {
      if (text_.substr(pos_, word.size()) != word)
        fail("invalid value");
      pos_ += word.size();
      Value v;
      if (word != "null")
      {
        v.type    = Value::Type::Bool;
        v.boolean = flag;
      }
      return v;
    }

    Value number()
    {
      std::size_t start = pos_;
      while (!eof() && std::string_view("+-0123456789.eE").find(text_[pos_]) != std::string_view::npos)
        ++pos_;
      if (start == pos_)
        fail("invalid value");
      std::string token(text_.substr(start, pos_ - start));
      char*       end = nullptr;
      double      d   = std::strtod(token.c_str(), &end);
      if (end == nullptr || *end != '\0')
      {
        pos_ = start;
        fail("invalid number");
      }
      Value v;
      v.type   = Value::Type::Number;
      v.number = d;
      return v;
    }

    static void append_utf8(std::string& out, std::uint32_t cp)
    {
      if (cp < 0x80)
      {
        out += static_cast<char>(cp);
      }
      else if (cp < 0x800)
      {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
      }
      else if (cp < 0x10000)
      {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
      }
      else
      {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
      }
    }

    std::uint32_t hex4()
    {
      if (pos_ + 4 > text_.size())
        fail("truncated \\u escape");
      std::uint32_t cp = 0;
      for (int i = 0; i < 4; ++i)
      {
        char c = text_[pos_++];
        cp <<= 4;
        if (c >= '0' && c <= '9')
          cp |= static_cast<std::uint32_t>(c - '0');
        else if (c >= 'a' && c <= 'f')
          cp |= static_cast<std::uint32_t>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F')
          cp |= static_cast<std::uint32_t>(c - 'A' + 10);
        else
          fail("invalid \\u escape");
      }
      return cp;
    }

    std::string string()
    {
      expect('"');
      std::string out;
      while (true)
      {
        if (eof())
          fail("unterminated string");
        char c = text_[pos_++];
        if (c == '"')
          break;
        if (static_cast<unsigned char>(c) < 0x20)
        {
          --pos_;
          fail("control character in string");
        }
        if (c != '\\')
        {
          out += c;
          continue;
        }
        if (eof())
          fail("unterminated string");
        char e = text_[pos_++];
        switch (e)
        {
        case '"':
          out += '"';
          break;
        case '\\':
          out += '\\';
          break;
        case '/':
          out += '/';
          break;
        case 'b':
          out += '\b';
          break;
        case 'f':
          out += '\f';
          break;
        case 'n':
          out += '\n';
          break;
        case 'r':
          out += '\r';
          break;
        case 't':
          out += '\t';
          break;
        case 'u':
          {
            std::uint32_t cp = hex4();
            if (cp >= 0xD800 && cp <= 0xDBFF)
            {
              if (text_.substr(pos_, 2) != "\\u")
                fail("unpaired surrogate");
              pos_ += 2;
              std::uint32_t lo = hex4();
              if (lo < 0xDC00 || lo > 0xDFFF)
                fail("invalid surrogate pair");
              cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            }
            else if (cp >= 0xDC00 && cp <= 0xDFFF)
            {
              fail("unpaired surrogate");
            }
            append_utf8(out, cp);
            break;
          }
        default:
          --pos_;
          fail("invalid escape sequence");
        }
      }
      return out;
    }

    Value array(int depth)
    {
      expect('[');
      Value v;
      v.type = Value::Type::Array;
      skip();
      while (true)
      {
        if (peek() == ']')
        {
          ++pos_;
          break;
        } // empty array or trailing comma
        v.array.push_back(value(depth + 1));
        skip();
        if (peek() == ',')
        {
          ++pos_;
          skip();
          continue;
        }
        expect(']');
        break;
      }
      return v;
    }

    Value object(int depth)
    {
      expect('{');
      Value v;
      v.type = Value::Type::Object;
      skip();
      while (true)
      {
        if (peek() == '}')
        {
          ++pos_;
          break;
        } // empty object or trailing comma
        if (peek() != '"')
          fail("expected a string key");
        std::string key = string();
        skip();
        expect(':');
        skip();
        Value member = value(depth + 1);
        v.keys.push_back(std::move(key));
        v.members.push_back(std::move(member));
        skip();
        if (peek() == ',')
        {
          ++pos_;
          skip();
          continue;
        }
        expect('}');
        break;
      }
      return v;
    }
  };

  inline Value parse(std::string_view text) { return Parser(text).parse(); }

} // namespace json
