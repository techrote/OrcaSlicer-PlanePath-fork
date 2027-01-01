"""Compile the exact first-use chooser/event-routing blocks against checked
stand-ins. This exercises precommit, cancel, dispatch ordering and role isolation;
it is not an interactive wxWidgets test. Run in an MSVC or C++ compiler shell."""
import argparse
import pathlib
import subprocess
import tempfile


def run(tab, options, compiler):
    t = tab.read_text(encoding="utf-8")
    start = t.index("        auto choose_pattern = ")
    stop = t.index("        Option id_option", start)
    chooser = t[start:stop]
    og = options.read_text(encoding="utf-8")
    start = og.index("        if (!m_disabled) {", og.index("field->m_on_change"))
    stop = og.index("\n    };", start)
    dispatch = og[start:stop]
    code = r'''
#include <any>
#include <map>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <stdexcept>
#include <iostream>
namespace boost {using std::any; using std::any_cast;}
namespace PlanePath { enum class ScriptSurface {Top, Bottom, InternalSolid}; }
constexpr int ipScriptedPlanePath=31, wxID_OK=1, wxOK=1, wxICON_ERROR=2;
#define _L(v) v
struct wxString { static const char* FromUTF8(const char* v){return v;} };
struct wxApp {void* plater(){return nullptr;}};
wxApp& wxGetApp(){static wxApp app;return app;}
struct Plater {struct SingleSnapshot {SingleSnapshot(void*){}};};
struct SuppressBackgroundProcessingUpdate {};
struct ConfigOptionString {std::string value; explicit ConfigOptionString(std::string v):value(v){}};
struct EnumOpt {int v=2;int getInt(){return v;}void setInt(int n){v=n;}};
struct Config {
    std::map<std::string,std::string> strings;
    std::map<std::string,EnumOpt> enums;
    std::string opt_string(const std::string& k){return strings.at(k);}
    EnumOpt* option(const std::string& k){return &enums.at(k);}
    void set_key_value(const std::string& k,ConfigOptionString* s){strings[k]=s->value;delete s;}
};
int result=0, opened=0, errors=0;
struct PlanePathPatternDialog {
    PlanePathPatternDialog(void*,std::string,std::string,PlanePath::ScriptSurface){++opened;}
    int ShowModal(){if(result<0)throw std::runtime_error("invalid"); return result;}
    std::string selection(){return "pin";}
    std::string parameters(){return "{\"x\":1}";}
};
struct MessageDialog {MessageDialog(void*,const char*,const char*,int){}void ShowModal(){++errors;}};
struct Harness {
    Config cfg,*m_config=&cfg;
    std::map<std::string,std::function<bool(const boost::any&)>> m_field_edit_interceptors;
    bool m_disabled=false;
    int dirty=0,reloads=0,ordinary=0;
    std::vector<std::string> notified;
    void reload_config(){++reloads;}
    void update_dirty(){++dirty;}
    void on_value_change(std::string k,boost::any){
        auto prefix=k.substr(0,k.find("_script_"));
        if(k.find("_script_")==std::string::npos)prefix=k.substr(0,k.size()-8);
        if(cfg.enums.at(prefix+"_pattern").v!=31 || cfg.strings.at(prefix+"_script_pattern")!="pin" ||
           cfg.strings.at(prefix+"_script_params")!="{\"x\":1}")throw std::logic_error("partial commit");
        notified.push_back(k);
    }
    void on_change_OG(const std::string& key,const boost::any& v){++ordinary;cfg.enums.at(key).v=boost::any_cast<int>(v);}
    void install(std::string prefix,PlanePath::ScriptSurface surface) {
        auto* group=this;
        const std::string pattern_key=prefix+"_pattern",id_key=prefix+"_script_pattern",params_key=prefix+"_script_params";
        cfg.enums[pattern_key]=EnumOpt{};
        cfg.strings[id_key]="";cfg.strings[params_key]="{}";
''' + chooser + r'''
    }
    void field(const std::string& opt_id,const boost::any& value) {
''' + dispatch + r'''
    }
};
int main(){
    std::vector<std::string> roles{"top_surface","bottom_surface","internal_solid_infill"};
    Harness h;
    for(int i=0;i<3;i++)h.install(roles[i],PlanePath::ScriptSurface(i));
    for(auto prefix:roles){
        auto key=prefix+"_pattern",id=prefix+"_script_pattern",params=prefix+"_script_params";
        result=0; int prev=opened;
        h.field(key,31);
        if(opened!=prev+1||h.cfg.enums[key].v!=2||h.cfg.strings[id]!=""||h.cfg.strings[params]!="{}"||h.dirty!=0) return 1;
        result=-1; int old_errors=errors;
        h.field(key,31);
        if(errors!=old_errors+1||h.cfg.enums[key].v!=2||h.cfg.strings[id]!=""||h.dirty!=0)return 2;
    }
    for(auto prefix:roles){
        auto key=prefix+"_pattern",id=prefix+"_script_pattern",params=prefix+"_script_params";
        result=1; int notifications=int(h.notified.size()),d=h.dirty,prev=opened;
        h.field(key,31);
        if(opened!=prev+1||h.cfg.enums[key].v!=31||h.cfg.strings[id]!="pin"||h.cfg.strings[params]!="{\"x\":1}"||
           h.dirty!=d+1||h.notified.size()!=notifications+3||h.notified.back()!=key) return 3;
        // Native enum change passes through, and existing unresolved package
        // remains explicitly stored (no automatic rebind on re-selection).
        h.field(key,2);
        h.cfg.strings[id]="unavailable#old";
        prev=opened; h.field(key,31);
        if(opened!=prev||h.cfg.strings[id]!="unavailable#old"||h.cfg.enums[key].v!=31) return 4;
    }
    if(h.ordinary!=6)return 5;
    std::cout<<"15 first-use, cancel, error, accepted, native and unavailable-pin cases passed\n";
}
'''
    with tempfile.TemporaryDirectory(prefix="pp-chooser-") as temp:
        p=pathlib.Path(temp); cpp=p/"fixture.cpp";cpp.write_text(code,encoding="utf-8")
        cl=pathlib.Path(compiler).name.lower() in ("cl","cl.exe")
        exe=p/("fixture.exe" if cl else "fixture")
        args=[compiler,"/nologo","/std:c++17","/EHsc",str(cpp),"/Fe:"+str(exe)] if cl else [compiler,"-std=c++17",str(cpp),"-o",str(exe)]
        subprocess.run(args,cwd=p,check=True); subprocess.run([str(exe)],cwd=p,check=True)


if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    root=pathlib.Path(__file__).resolve().parents[2]/"src/slic3r/GUI"
    parser.add_argument("--tab",type=pathlib.Path,default=root/"Tab.cpp")
    parser.add_argument("--options",type=pathlib.Path,default=root/"OptionsGroup.cpp")
    parser.add_argument("--compiler",default="cl" if __import__("os").name=="nt" else "c++")
    args=parser.parse_args();run(args.tab,args.options,args.compiler)

