using System;
using System.Collections.Generic;
using System.IO;
using System.Web.Script.Serialization;
internal sealed class DecorationPreferences {
    internal string Mode="Off";
    internal bool Notepad=true,Explorer=true;
    internal static DecorationPreferences Load(string path){
        if(!File.Exists(path))return new DecorationPreferences();
        var d=new JavaScriptSerializer().DeserializeObject(Protocol.Read(path)) as Dictionary<string,object>;
        if(d==null||d.Count!=4||!d.ContainsKey("schema")||!(d["schema"] is int)||(int)d["schema"]!=1||!d.ContainsKey("Mode")||!(d["Mode"] is string)||!d.ContainsKey("Notepad")||!(d["Notepad"] is bool)||!d.ContainsKey("Explorer")||!(d["Explorer"] is bool))throw new InvalidDataException("Invalid decoration preferences. Choose Off / SLATE / EMBER / AERO and save again.");
        string mode=(string)d["Mode"];if(mode!="Off"&&mode!="SLATE"&&mode!="EMBER"&&mode!="AERO")throw new InvalidDataException("Unknown decoration mode.");
        return new DecorationPreferences{Mode=mode,Notepad=(bool)d["Notepad"],Explorer=(bool)d["Explorer"]};
    }
    internal void Save(string path){
        if(Mode!="Off"&&Mode!="SLATE"&&Mode!="EMBER"&&Mode!="AERO")throw new InvalidDataException("Unknown decoration mode.");
        Protocol.Write(path,new JavaScriptSerializer().Serialize(new Dictionary<string,object>{{"schema",1},{"Mode",Mode},{"Notepad",Notepad},{"Explorer",Explorer}}));
    }
}
