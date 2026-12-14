// Inspection-only RC reader. Never loads a DLL, invokes a bang or evaluates code.
// The supported grammar follows lsapi/SettingsFileParser.cpp and MathParser.cpp.
using System;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;
using System.Collections.Generic;
using System.Globalization;

namespace LiteStepTheme {
 public sealed class Issue { public string Code, Message, File; public int Line; }
 public sealed class Entry { public string Key, Raw, Value, FirstValue, File, State; public int Line; }
 public sealed class Document { public string File; public int Lines; }
 public sealed class Result {
  public List<Entry> Entries = new List<Entry>();
  public List<Issue> Issues = new List<Issue>();
  public List<Document> Documents = new List<Document>();
  public Dictionary<string,string> Settings = new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
 }
 public sealed class Reader {
  readonly string root, theme;
  readonly Dictionary<string,string> variables = new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
  readonly HashSet<string> pinned = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
  readonly HashSet<string> trail = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
  readonly Result result = new Result();
  int totalLines, expansionCount;
  public Reader(string archiveRoot, string entry, Dictionary<string,string> environment) {
   root=Path.GetFullPath(archiveRoot).TrimEnd('\\','/')+Path.DirectorySeparatorChar;
   theme=Path.GetDirectoryName(Path.GetFullPath(entry))+Path.DirectorySeparatorChar;
   foreach(var pair in environment){variables[pair.Key]=pair.Value;pinned.Add(pair.Key);}
   variables["ThemeDir"]=theme;pinned.Add("ThemeDir");
  }
  public static string StripComment(string line) {
   char quote='\0';int brackets=0;
   for(int i=0;i<line.Length;i++){
    char c=line[i];
    if(c=='[')brackets++;else if(c==']'&&brackets>0)brackets--;
    else if(c=='"'||c=='\''){if(quote==c)quote='\0';else if(quote=='\0')quote=c;}
    else if(c==';'&&quote=='\0'&&brackets==0)return line.Substring(0,i).Trim();
   }
   return line.Trim();
  }
  public static string Token(string value) {
   value=value.Trim();if(value.Length==0)return "";
   if(value[0]=='"'||value[0]=='\''){
    int end=value.IndexOf(value[0],1);if(end<0)throw new FormatException("Unclosed quote");
    return value.Substring(1,end-1);
   }
   var m=Regex.Match(value,@"^\S+");return m.Value;
  }
  string Expand(string text, HashSet<string> seen, int depth) {
   if(depth>32||++expansionCount>100000)throw new FormatException("Variable expansion limit reached");
   string expanded=Regex.Replace(text,@"\$([^$\r\n]+)\$",m=>{
    string name=m.Groups[1].Value,v;
    if(!variables.TryGetValue(name,out v))return m.Value;
    if(seen.Contains(name))throw new FormatException("Variable cycle: "+name);
    var next=new HashSet<string>(seen,StringComparer.OrdinalIgnoreCase);next.Add(name);
    return Expand(pinned.Contains(name)?v:Token(v),next,depth+1);
   });
   if(expanded.Length>65536)throw new FormatException("Expanded value is too long");
   return expanded;
  }
  public string Expand(string text){return Expand(text,new HashSet<string>(StringComparer.OrdinalIgnoreCase),0);}
  void Issue(string code,string message,string file,int line){if(result.Issues.Count<2000)result.Issues.Add(new Issue{Code=code,Message=message,File=file,Line=line});}
  string Relative(string file){return file.StartsWith(root,StringComparison.OrdinalIgnoreCase)?file.Substring(root.Length):file;}
  string Confine(string file) {
   string full=Path.GetFullPath(file);
   if(!full.StartsWith(root,StringComparison.OrdinalIgnoreCase))throw new FormatException("Reference is outside the imported archive");
   string check=full;
   while(check.Length>=root.TrimEnd('\\').Length){
    if((File.Exists(check)||Directory.Exists(check))&&(File.GetAttributes(check)&FileAttributes.ReparsePoint)!=0)throw new FormatException("Linked paths are not allowed");
    check=Path.GetDirectoryName(check);if(check==null)break;
   }
   return full;
  }
  sealed class Branch { public bool Parent, Active, Taken, Unknown, ElseSeen; }
  void Read(string path,int depth) {
   path=Confine(path);
   if(depth>32||result.Documents.Count>=512)throw new FormatException("Include limit reached");
   if(!trail.Add(path)){Issue("include-cycle","Recursive include",Relative(path),0);return;}
   try{
    if(!File.Exists(path)){Issue("missing-include","Included file is missing",Relative(path),0);return;}
    if(new FileInfo(path).Length>4*1024*1024)throw new FormatException("Configuration file exceeds 4 MB");
    // Historical archives commonly contain ANSI text; BOM/valid UTF-8 wins.
    byte[] bytes=File.ReadAllBytes(path);string text;
    if(bytes.Length>=2&&((bytes[0]==255&&bytes[1]==254)||(bytes[0]==254&&bytes[1]==255)))text=File.ReadAllText(path);
    else {try{text=new UTF8Encoding(false,true).GetString(bytes).TrimStart('\uFEFF');}catch(DecoderFallbackException){text=Encoding.GetEncoding(1252).GetString(bytes);}}
    string[] lines=text.Replace("\r\n","\n").Replace('\r','\n').Split('\n');
    result.Documents.Add(new Document{File=Relative(path),Lines=lines.Length});
    var branches=new List<Branch>();var prefixes=new List<string>();
    for(int i=0;i<lines.Length;i++){
     if(++totalLines>100000)throw new FormatException("Configuration line limit reached");
     string line=StripComment(lines[i]);if(line.Length==0)continue;
     int number=i+1;string file=Relative(path);
     bool active=branches.Count==0||branches[branches.Count-1].Active;
     if(line=="}"){if(prefixes.Count>0)prefixes.RemoveAt(prefixes.Count-1);else Issue("syntax","Unexpected closing brace",file,number);continue;}
     var match=Regex.Match(line,@"^(\S+)(?:\s+(.*))?$");string key=match.Groups[1].Value, raw=match.Groups[2].Value;
     string lower=key.ToLowerInvariant();
     if(lower=="if"){
      var b=new Branch{Parent=active};
      if(active){try{b.Active=Expression.Truth(new Expression(Expand(raw),Resolve,variables.ContainsKey).Evaluate());b.Taken=b.Active;}
       catch(FormatException ex){b.Unknown=true;Issue("condition-unresolved",ex.Message,file,number);}}
      branches.Add(b);continue;
     }
     if(lower=="else"||lower=="elseif"||lower=="endif"){
      if(branches.Count==0){Issue("syntax","Unmatched "+key,file,number);continue;}
      var b=branches[branches.Count-1];
      if(lower=="endif"){branches.RemoveAt(branches.Count-1);continue;}
      if(b.ElseSeen){Issue("syntax","Branch after Else",file,number);b.Active=false;b.Unknown=true;continue;}
      b.Active=false;
      if(lower=="else") {b.ElseSeen=true;b.Active=b.Parent&&!b.Taken&&!b.Unknown;}
      else if(b.Parent&&!b.Taken&&!b.Unknown){try{b.Active=Expression.Truth(new Expression(Expand(raw),Resolve,variables.ContainsKey).Evaluate());b.Taken=b.Active;}
       catch(FormatException ex){b.Unknown=true;Issue("condition-unresolved",ex.Message,file,number);}}
      continue;
     }
     // A key followed by a brace introduces an RC prefix block.
     int next=i+1;while(next<lines.Length&&StripComment(lines[next]).Length==0)next++;
     string prefix=prefixes.Count==0?"":prefixes[prefixes.Count-1];
     string expandedKey=(key.StartsWith("*")?"*":"")+prefix+(key=="-"?"":key.TrimStart('*'));
     if(next<lines.Length&&StripComment(lines[next])=="{"){prefixes.Add(expandedKey.TrimStart('*'));i=next;continue;}
     if(line=="{"){Issue("syntax","Unexpected opening brace",file,number);continue;}
     key=expandedKey;
     if(prefixes.Count>0)raw=Regex.Replace(raw,@"@+",m=>{int level=prefixes.Count-m.Length;return level>=0?prefixes[level]:"";});
     string state=active?"active":(branches.Exists(b=>b.Unknown)?"unresolved":"inactive");
     var entry=new Entry{Key=key,Raw=raw,Value=raw,File=file,Line=number,State=state};result.Entries.Add(entry);
     if(!active)continue;
     if(lower=="include"){
      try{
       entry.Value=Expand(raw);string include=Expand(Token(raw));
       if(include.Contains("$"))throw new FormatException("Include contains unresolved variables: "+include);
       if(include.Length==0)throw new FormatException("Empty include");
       string target=Path.IsPathRooted(include)?include:Path.Combine(Path.GetDirectoryName(path),include);
       Read(target,depth+1);
      }catch(Exception ex){if(!(ex is FormatException||ex is IOException||ex is UnauthorizedAccessException||ex is ArgumentException))throw;Issue("include-unresolved",ex.Message,file,number);}
     }else if(lower=="includefolder")Issue("unsupported-directive","IncludeFolder needs an adapter; directory contents were not guessed",file,number);
     else if(!key.StartsWith("*")){
      if(pinned.Contains(key)) {Issue("host-variable","Host supplies "+key+" for this import",file,number);}
      else if(!variables.ContainsKey(key)){variables.Add(key,raw);result.Settings[key]=raw;}
      else Issue("duplicate-setting","First value retained for "+key,file,number);
     }
    }
    if(branches.Count>0)Issue("syntax","Unclosed conditional",Relative(path),lines.Length);
    if(prefixes.Count>0)Issue("syntax","Unclosed prefix block",Relative(path),lines.Length);
   }finally{trail.Remove(path);}
  }
  object Resolve(string name){string v;if(!variables.TryGetValue(name,out v))throw new FormatException("Unknown variable: "+name);v=Expand(v).Trim();if(v.Contains("$"))throw new FormatException("Unresolved variable: "+name);bool quoted=v.StartsWith("\"")||v.StartsWith("'");return Expression.Scalar(quoted?Token(v):v,quoted);}
  public Result Inspect(string entry) {
   Read(entry,0);
   foreach(var e in result.Entries)if(e.State=="active"){
    try{e.Value=Expand(e.Raw);e.FirstValue=Expand(Token(e.Raw));}catch(FormatException ex){Issue("variable-unresolved",ex.Message,e.File,e.Line);}
   }
   var keys=new List<string>(result.Settings.Keys);
   foreach(string key in keys){try{result.Settings[key]=Expand(result.Settings[key]);}catch(FormatException){}}
   return result;
  }
 }

 // Restricted expression grammar, not PowerShell, JavaScript or shell evaluation.
 public sealed class Expression {
  readonly List<string> tokens=new List<string>();int at,depth;
  readonly Func<string,object> resolve;readonly Func<string,bool> defined;
  public Expression(string input,Func<string,object> resolver,Func<string,bool> exists){
   resolve=resolver;defined=exists;
   var pattern=new Regex(@"\G\s*(""[^""]*""|'[^']*'|\d+(?:\.\d+)?|[A-Za-z_][A-Za-z0-9_]*|>=|<=|!=|<>|==|&&|\|\||[()+*/%<>=!\-])");
   int pos=0;while(pos<input.Length){if(input.Substring(pos).Trim().Length==0)break;var m=pattern.Match(input,pos);if(!m.Success)throw new FormatException("Unsupported expression: "+input);tokens.Add(m.Groups[1].Value);pos=m.Index+m.Length;if(tokens.Count>1024)throw new FormatException("Expression limit reached");}
  }
  public static object Scalar(string text,bool quoted){
   if(quoted)return text;
   if(text==""||Regex.IsMatch(text,@"^(true|on|yes)$",RegexOptions.IgnoreCase))return true;
   if(Regex.IsMatch(text,@"^(false|off|no)$",RegexOptions.IgnoreCase))return false;
   double n;if(double.TryParse(text,NumberStyles.Float,CultureInfo.InvariantCulture,out n))return n;
   return text;
  }
  public static bool Truth(object o){if(o is bool)return (bool)o;if(o is double)return (double)o!=0;if(o is string)throw new FormatException("String used as a condition");throw new FormatException("Unknown condition");}
  static double Number(object o){if(o is double)return (double)o;if(o is bool)return (bool)o?1:0;throw new FormatException("Expected a number");}
  string Peek(){return at<tokens.Count?tokens[at].ToLowerInvariant():"";}
  bool Take(string token){if(Peek()==token){at++;return true;}return false;}
  object Primary(){
   if(++depth>64)throw new FormatException("Expression nesting limit reached");
   try{
    if(Take("(") ){object o=Or();if(!Take(")"))throw new FormatException("Missing closing parenthesis");return o;}
    if(Take("!")||Take("not"))return !Truth(Primary());
    if(Take("-"))return -Number(Primary());if(Take("+"))return Number(Primary());
    if(Take("defined")){if(!Take("(")||at>=tokens.Count)throw new FormatException("Invalid defined()");string name=tokens[at++];if(!Regex.IsMatch(name,@"^[A-Za-z_][A-Za-z0-9_]*$")||!Take(")"))throw new FormatException("Invalid defined()");return defined(name);}
    if(at>=tokens.Count)throw new FormatException("Incomplete expression");string t=tokens[at++];
    if(t.StartsWith("\"")||t.StartsWith("'"))return t.Substring(1,t.Length-2);
    if(Regex.IsMatch(t,@"^(true|false|on|off|yes|no)$",RegexOptions.IgnoreCase)||char.IsDigit(t[0]))return Scalar(t,false);
    if(!Regex.IsMatch(t,@"^[A-Za-z_][A-Za-z0-9_]*$"))throw new FormatException("Unexpected token: "+t);
    return resolve(t);
   }finally{depth--;}
  }
  object Multiply(){object a=Primary();while(Peek()=="*"||Peek()=="/"||Peek()=="%"){string op=tokens[at++];double b=Number(Primary()),n=Number(a);if(b==0&&op!="*")throw new FormatException("Division by zero");a=op=="*"?n*b:op=="/"?n/b:n%b;}return a;}
  object Add(){object a=Multiply();while(Peek()=="+"||Peek()=="-"){string op=tokens[at++];double b=Number(Multiply());a=op=="+"?Number(a)+b:Number(a)-b;}return a;}
  object Compare(){object a=Add();while(new List<string>{"=","==","!=","<>",">","<",">=","<="}.Contains(Peek())){
   string op=tokens[at++];object b=Add();int c;
   if(a is string&&b is string)c=StringComparer.OrdinalIgnoreCase.Compare((string)a,(string)b);else c=Number(a).CompareTo(Number(b));
   a=op=="="||op=="=="?c==0:op=="!="||op=="<>"?c!=0:op==">"?c>0:op=="<"?c<0:op==">="?c>=0:c<=0;
  }return a;}
  object And(){object a=Compare();while(Take("and")||Take("&&")){object b=Compare();a=Truth(a)&Truth(b);}return a;}
  object Or(){object a=And();while(Take("or")||Take("||")){object b=And();a=Truth(a)|Truth(b);}return a;}
  public object Evaluate(){object o=Or();if(at!=tokens.Count)throw new FormatException("Unsupported expression tail");return o;}
 }
}
