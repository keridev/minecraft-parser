#include <windows.h>
#include <jni.h>
#include <jvmti.h>
#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <sstream>
#include <ctime>
#include <iomanip>
#include <set>
#include <algorithm>

typedef jint (JNICALL *JNI_GetCreatedJavaVMs_t)(JavaVM**, jsize, jsize*);
typedef jint (JNICALL *JNI_CreateJavaVM_t)(JavaVM**, void**, void*);

static JavaVM* g_jvm = nullptr;
static JNIEnv* g_env = nullptr;
static std::ofstream g_logFile;
static std::ofstream g_mappingFile;
static std::set<std::string> g_processedClasses;
static HMODULE g_hModule = nullptr;

static bool g_includeJavaClasses = false;
static bool g_verboseOutput = true;

std::string JStringToString(JNIEnv* env, jstring jstr) {
    if (jstr == nullptr) return "<null>";
    const char* chars = env->GetStringUTFChars(jstr, nullptr);
    if (chars == nullptr) return "<error>";
    std::string result(chars);
    env->ReleaseStringUTFChars(jstr, chars);
    return result;
}

std::string GetTypeSignature(JNIEnv* env, jclass clazz) {
    if (clazz == nullptr) return "<null>";
    jclass classClass = env->FindClass("java/lang/Class");
    if (classClass == nullptr) return "<error>";
    jmethodID getNameMethod = env->GetMethodID(classClass, "getName", "()Ljava/lang/String;");
    jstring nameStr = (jstring)env->CallObjectMethod(clazz, getNameMethod);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return "<error>";
    }
    return JStringToString(env, nameStr);
}

void Log(const std::string& message) {
    std::cout << message << std::endl;
    if (g_logFile.is_open()) {
        g_logFile << message << std::endl;
        g_logFile.flush();
    }
}

std::string GetTimestamp() {
    time_t now = time(nullptr);
    struct tm timeinfo;
    localtime_s(&timeinfo, &now);
    std::ostringstream oss;
    oss << std::put_time(&timeinfo, "%Y-%m-%d %H:%M:%S");
    return oss.str();
}

bool ShouldIncludeClass(const std::string& className) {
    if (className.find("net.minecraft") != std::string::npos ||
        className.find("net/minecraft") != std::string::npos ||
        className.find("com.mojang") != std::string::npos ||
        className.find("com/mojang") != std::string::npos) {
        return true;
    }
    
    if (className.length() <= 3 && 
        className.find('.') == std::string::npos && 
        className.find('/') == std::string::npos) {
        return true;
    }
    
    if (!g_includeJavaClasses) {
        if (className.find("java.") == 0 || className.find("java/") == 0 ||
            className.find("javax.") == 0 || className.find("javax/") == 0 ||
            className.find("sun.") == 0 || className.find("sun/") == 0 ||
            className.find("com.sun.") == 0 || className.find("com/sun/") == 0 ||
            className.find("jdk.") == 0 || className.find("jdk/") == 0 ||
            className.find("org.lwjgl") == 0) {
            return false;
        }
    }
    return true;
}

std::string ReadableTypeName(std::string name) {
    int arrayDepth = 0;
    while (name.length() > arrayDepth && name[arrayDepth] == '[') {
        arrayDepth++;
    }
    
    std::string baseType = name.substr(arrayDepth);
    std::string result;
    
    if (baseType == "Z") result = "boolean";
    else if (baseType == "B") result = "byte";
    else if (baseType == "C") result = "char";
    else if (baseType == "S") result = "short";
    else if (baseType == "I") result = "int";
    else if (baseType == "J") result = "long";
    else if (baseType == "F") result = "float";
    else if (baseType == "D") result = "double";
    else if (baseType == "V") result = "void";
    else {
        if (baseType.length() > 0 && baseType[0] == 'L' && baseType.back() == ';') {
            baseType = baseType.substr(1, baseType.length() - 2);
        }
        std::replace(baseType.begin(), baseType.end(), '/', '.');
        result = baseType;
    }
    
    for (int i = 0; i < arrayDepth; i++) {
        result += "[]";
    }
    return result;
}

std::string GetAccessModifier(jint modifiers) {
    if (modifiers & 0x0001) return "public";
    if (modifiers & 0x0002) return "private";
    if (modifiers & 0x0004) return "protected";
    return "";
}

std::string GetNonAccessModifiers(jint modifiers) {
    std::vector<std::string> mods;
    if (modifiers & 0x0008) mods.push_back("static");
    if (modifiers & 0x0010) mods.push_back("final");
    if (modifiers & 0x0020) mods.push_back("synchronized");
    if (modifiers & 0x0040) mods.push_back("volatile");
    if (modifiers & 0x0080) mods.push_back("transient");
    if (modifiers & 0x0100) mods.push_back("native");
    if (modifiers & 0x0400) mods.push_back("abstract");
    
    std::string result;
    for (const auto& mod : mods) {
        if (!result.empty()) result += " ";
        result += mod;
    }
    return result;
}

std::string GetModifierString(jint modifiers) {
    std::string access = GetAccessModifier(modifiers);
    std::string other = GetNonAccessModifiers(modifiers);
    if (access.empty() && other.empty()) return "";
    if (access.empty()) return other;
    if (other.empty()) return access;
    return access + " " + other;
}

bool AttachToJVM() {
    HMODULE hJVM = GetModuleHandleW(L"jvm.dll");
    if (hJVM == nullptr) {
        Log("[!] jvm.dll not found in process");
        return false;
    }
    
    JNI_GetCreatedJavaVMs_t pGetCreatedJavaVMs = 
        (JNI_GetCreatedJavaVMs_t)GetProcAddress(hJVM, "JNI_GetCreatedJavaVMs");
    if (pGetCreatedJavaVMs == nullptr) return false;
    
    jsize vmCount = 0;
    jint result = pGetCreatedJavaVMs(&g_jvm, 1, &vmCount);
    if (result != JNI_OK || vmCount == 0 || g_jvm == nullptr) return false;
    
    result = g_jvm->AttachCurrentThread((void**)&g_env, nullptr);
    if (result != JNI_OK || g_env == nullptr) return false;
    
    Log("[+] Successfully attached to JVM");
    return true;
}

void EnumerateConstructors(JNIEnv* env, jclass targetClass, std::vector<std::string>& outList) {
    jclass classClass = env->FindClass("java/lang/Class");
    jmethodID getDeclaredConstructors = env->GetMethodID(classClass, "getDeclaredConstructors", "()[Ljava/lang/reflect/Constructor;");
    jobjectArray constructors = (jobjectArray)env->CallObjectMethod(targetClass, getDeclaredConstructors);
    if (env->ExceptionCheck() || constructors == nullptr) { env->ExceptionClear(); return; }
    
    jsize ctorCount = env->GetArrayLength(constructors);
    jclass ctorClass = env->FindClass("java/lang/reflect/Constructor");
    jmethodID getParameterTypes = env->GetMethodID(ctorClass, "getParameterTypes", "()[Ljava/lang/Class;");
    jmethodID getModifiers = env->GetMethodID(ctorClass, "getModifiers", "()I");
    jmethodID getName = env->GetMethodID(ctorClass, "getName", "()Ljava/lang/String;");

    for (jsize i = 0; i < ctorCount; i++) {
        jobject ctor = env->GetObjectArrayElement(constructors, i);
        if (ctor == nullptr) continue;
        jobjectArray paramTypes = (jobjectArray)env->CallObjectMethod(ctor, getParameterTypes);
        jint modifiers = env->CallIntMethod(ctor, getModifiers);
        jstring nameStr = (jstring)env->CallObjectMethod(ctor, getName);
        std::string rawName = JStringToString(env, nameStr);
        size_t lastDot = rawName.find_last_of('.');
        std::string simpleName = (lastDot != std::string::npos) ? rawName.substr(lastDot + 1) : rawName;
        std::string params;
        if (paramTypes != nullptr) {
            jsize paramCount = env->GetArrayLength(paramTypes);
            for (jsize j = 0; j < paramCount; j++) {
                jclass paramType = (jclass)env->GetObjectArrayElement(paramTypes, j);
                if (j > 0) params += ", ";
                params += ReadableTypeName(GetTypeSignature(env, paramType));
                env->DeleteLocalRef(paramType);
            }
        }
        std::string modStr = GetModifierString(modifiers);
        outList.push_back("    " + (modStr.empty() ? "" : modStr + " ") + simpleName + "(" + params + ");");
        env->DeleteLocalRef(ctor);
    }
}

void EnumerateMethods(JNIEnv* env, jclass targetClass, std::vector<std::string>& outList) {
    jclass classClass = env->FindClass("java/lang/Class");
    jmethodID getDeclaredMethods = env->GetMethodID(classClass, "getDeclaredMethods", "()[Ljava/lang/reflect/Method;");
    jobjectArray methods = (jobjectArray)env->CallObjectMethod(targetClass, getDeclaredMethods);
    if (env->ExceptionCheck() || methods == nullptr) { env->ExceptionClear(); return; }
    
    jsize methodCount = env->GetArrayLength(methods);
    jclass methodClass = env->FindClass("java/lang/reflect/Method");
    jmethodID getMethodName = env->GetMethodID(methodClass, "getName", "()Ljava/lang/String;");
    jmethodID getReturnType = env->GetMethodID(methodClass, "getReturnType", "()Ljava/lang/Class;");
    jmethodID getParameterTypes = env->GetMethodID(methodClass, "getParameterTypes", "()[Ljava/lang/Class;");
    jmethodID getModifiers = env->GetMethodID(methodClass, "getModifiers", "()I");
    
    for (jsize i = 0; i < methodCount; i++) {
        jobject method = env->GetObjectArrayElement(methods, i);
        if (method == nullptr) continue;
        jstring methodName = (jstring)env->CallObjectMethod(method, getMethodName);
        jclass returnType = (jclass)env->CallObjectMethod(method, getReturnType);
        jobjectArray paramTypes = (jobjectArray)env->CallObjectMethod(method, getParameterTypes);
        jint modifiers = env->CallIntMethod(method, getModifiers);
        std::string name = JStringToString(env, methodName);
        std::string retTypeName = ReadableTypeName(GetTypeSignature(env, returnType));
        std::string params;
        if (paramTypes != nullptr) {
            jsize paramCount = env->GetArrayLength(paramTypes);
            for (jsize j = 0; j < paramCount; j++) {
                jclass paramType = (jclass)env->GetObjectArrayElement(paramTypes, j);
                if (j > 0) params += ", ";
                params += ReadableTypeName(GetTypeSignature(env, paramType));
                env->DeleteLocalRef(paramType);
            }
        }
        std::string modStr = GetModifierString(modifiers);
        outList.push_back("    " + (modStr.empty() ? "" : modStr + " ") + retTypeName + " " + name + "(" + params + ");");
        env->DeleteLocalRef(method);
    }
}

void EnumerateFields(JNIEnv* env, jclass targetClass, std::vector<std::string>& outList) {
    jclass classClass = env->FindClass("java/lang/Class");
    jmethodID getDeclaredFields = env->GetMethodID(classClass, "getDeclaredFields", "()[Ljava/lang/reflect/Field;");
    jobjectArray fields = (jobjectArray)env->CallObjectMethod(targetClass, getDeclaredFields);
    if (env->ExceptionCheck() || fields == nullptr) { env->ExceptionClear(); return; }
    
    jsize fieldCount = env->GetArrayLength(fields);
    jclass fieldClass = env->FindClass("java/lang/reflect/Field");
    jmethodID getFieldName = env->GetMethodID(fieldClass, "getName", "()Ljava/lang/String;");
    jmethodID getFieldType = env->GetMethodID(fieldClass, "getType", "()Ljava/lang/Class;");
    jmethodID getModifiers = env->GetMethodID(fieldClass, "getModifiers", "()I");
    
    for (jsize i = 0; i < fieldCount; i++) {
        jobject field = env->GetObjectArrayElement(fields, i);
        if (field == nullptr) continue;
        jstring fieldName = (jstring)env->CallObjectMethod(field, getFieldName);
        jclass fieldType = (jclass)env->CallObjectMethod(field, getFieldType);
        jint modifiers = env->CallIntMethod(field, getModifiers);
        std::string name = JStringToString(env, fieldName);
        std::string typeName = ReadableTypeName(GetTypeSignature(env, fieldType));
        std::string modStr = GetModifierString(modifiers);
        outList.push_back("    " + (modStr.empty() ? "" : modStr + " ") + typeName + " " + name + ";");
        env->DeleteLocalRef(field);
    }
}

std::string GetSuperclassName(JNIEnv* env, jclass targetClass) {
    jclass classClass = env->FindClass("java/lang/Class");
    jmethodID getSuperclass = env->GetMethodID(classClass, "getSuperclass", "()Ljava/lang/Class;");
    jclass superclass = (jclass)env->CallObjectMethod(targetClass, getSuperclass);
    if (env->ExceptionCheck() || superclass == nullptr) { env->ExceptionClear(); return ""; }
    std::string name = GetTypeSignature(env, superclass);
    env->DeleteLocalRef(superclass);
    return (name == "java.lang.Object") ? "" : name;
}

void ProcessClass(JNIEnv* env, jclass clazz, const std::string& className) {
    if (g_processedClasses.find(className) != g_processedClasses.end() || !ShouldIncludeClass(className)) return;
    g_processedClasses.insert(className);
    
    jclass classClass = env->FindClass("java/lang/Class");
    jmethodID getModifiers = env->GetMethodID(classClass, "getModifiers", "()I");
    jint classModifiers = env->CallIntMethod(clazz, getModifiers);
    std::string modStr = GetModifierString(classModifiers);
    
    g_mappingFile << "\n" << (modStr.empty() ? "" : modStr + " ") << "class " << className;
    std::string superclass = GetSuperclassName(env, clazz);
    if (!superclass.empty()) g_mappingFile << " extends " << superclass;
    
    jmethodID getInterfaces = env->GetMethodID(classClass, "getInterfaces", "()[Ljava/lang/Class;");
    jobjectArray interfaces = (jobjectArray)env->CallObjectMethod(clazz, getInterfaces);
    if (interfaces != nullptr && env->GetArrayLength(interfaces) > 0) {
        g_mappingFile << " implements ";
        jsize ifaceCount = env->GetArrayLength(interfaces);
        for (jsize i = 0; i < ifaceCount; i++) {
            jclass iface = (jclass)env->GetObjectArrayElement(interfaces, i);
            if (i > 0) g_mappingFile << ", ";
            g_mappingFile << GetTypeSignature(env, iface);
            env->DeleteLocalRef(iface);
        }
    }
    
    g_mappingFile << " {" << std::endl;
    std::vector<std::string> fields, constructors, methods;
    EnumerateFields(env, clazz, fields);
    EnumerateConstructors(env, clazz, constructors);
    EnumerateMethods(env, clazz, methods);
    
    if (!fields.empty()) {
        g_mappingFile << "\n    // Fields" << std::endl;
        for (const auto& s : fields) g_mappingFile << s << std::endl;
    }
    if (!constructors.empty()) {
        g_mappingFile << "\n    // Constructors" << std::endl;
        for (const auto& s : constructors) g_mappingFile << s << std::endl;
    }
    if (!methods.empty()) {
        g_mappingFile << "\n    // Methods" << std::endl;
        for (const auto& s : methods) g_mappingFile << s << std::endl;
    }
    g_mappingFile << "}" << std::endl;
    if (g_verboseOutput) Log("[+] Mapped: " + className);
}

void MapClassesViaClassLoaderReflection() {
    Log("\n[*] Enumerating via ClassLoader reflection...");
    jclass threadClass = g_env->FindClass("java/lang/Thread");
    if (threadClass == nullptr) return;
    jmethodID currentThread = g_env->GetStaticMethodID(threadClass, "currentThread", "()Ljava/lang/Thread;");
    jobject thread = g_env->CallStaticObjectMethod(threadClass, currentThread);
    jmethodID getContextClassLoader = g_env->GetMethodID(threadClass, "getContextClassLoader", "()Ljava/lang/ClassLoader;");
    jobject classLoader = g_env->CallObjectMethod(thread, getContextClassLoader);
    
    if (classLoader == nullptr) {
        jclass clClass = g_env->FindClass("java/lang/ClassLoader");
        jmethodID getSystemClassLoader = g_env->GetStaticMethodID(clClass, "getSystemClassLoader", "()Ljava/lang/ClassLoader;");
        classLoader = g_env->CallStaticObjectMethod(clClass, getSystemClassLoader);
    }
    if (classLoader == nullptr) return;
    
    jclass classLoaderClass = g_env->GetObjectClass(classLoader);
    jclass fieldClass = g_env->FindClass("java/lang/reflect/Field");
    jclass clazz = g_env->FindClass("java/lang/Class");
    jmethodID getDeclaredField = g_env->GetMethodID(clazz, "getDeclaredField", "(Ljava/lang/String;)Ljava/lang/reflect/Field;");
    
    jclass currentClass = classLoaderClass;
    jobject classesField = nullptr;
    while (currentClass != nullptr && classesField == nullptr) {
        jstring fieldName = g_env->NewStringUTF("classes");
        classesField = g_env->CallObjectMethod(currentClass, getDeclaredField, fieldName);
        g_env->DeleteLocalRef(fieldName);
        if (g_env->ExceptionCheck()) {
            g_env->ExceptionClear();
            classesField = nullptr;
            jmethodID getSuperclass = g_env->GetMethodID(clazz, "getSuperclass", "()Ljava/lang/Class;");
            currentClass = (jclass)g_env->CallObjectMethod(currentClass, getSuperclass);
        }
    }
    if (classesField == nullptr) return;
    
    jmethodID setAccessible = g_env->GetMethodID(fieldClass, "setAccessible", "(Z)V");
    g_env->CallVoidMethod(classesField, setAccessible, JNI_TRUE);
    if (g_env->ExceptionCheck()) { g_env->ExceptionClear(); return; }
    
    jmethodID fieldGet = g_env->GetMethodID(fieldClass, "get", "(Ljava/lang/Object;)Ljava/lang/Object;");
    jobject classesVector = g_env->CallObjectMethod(classesField, fieldGet, classLoader);
    if (g_env->ExceptionCheck() || classesVector == nullptr) { g_env->ExceptionClear(); return; }
    
    jclass vectorClass = g_env->GetObjectClass(classesVector);
    jmethodID toArray = g_env->GetMethodID(vectorClass, "toArray", "()[Ljava/lang/Object;");
    jobjectArray classArray = (jobjectArray)g_env->CallObjectMethod(classesVector, toArray);
    if (classArray == nullptr) return;
    
    jsize classCount = g_env->GetArrayLength(classArray);
    for (jsize i = 0; i < classCount; i++) {
        jclass cls = (jclass)g_env->GetObjectArrayElement(classArray, i);
        if (cls != nullptr) {
            ProcessClass(g_env, cls, GetTypeSignature(g_env, cls));
            g_env->DeleteLocalRef(cls);
        }
    }
}

void MapKnownClasses() {
    Log("\n[*] Probing known Minecraft classes...");
    jclass classClass = g_env->FindClass("java/lang/Class");
    jmethodID forName = g_env->GetStaticMethodID(classClass, "forName", "(Ljava/lang/String;)Ljava/lang/Class;");
    
    std::vector<std::string> knownClasses = {
        "net.minecraft.client.Minecraft", "net.minecraft.client.main.Main",
        "net.minecraft.client.entity.EntityPlayerSP", "net.minecraft.world.World",
        "net.minecraft.client.multiplayer.WorldClient", "net.minecraft.network.NetworkManager",
        "ave", "bao", "ahb", "bsu", "bdf", "bdu", "bfl"
    };
    
    for (const auto& className : knownClasses) {
        jstring classNameStr = g_env->NewStringUTF(className.c_str());
        jclass clazz = (jclass)g_env->CallStaticObjectMethod(classClass, forName, classNameStr);
        if (g_env->ExceptionCheck()) { g_env->ExceptionClear(); }
        else if (clazz != nullptr) {
            ProcessClass(g_env, clazz, className);
            g_env->DeleteLocalRef(clazz);
        }
        g_env->DeleteLocalRef(classNameStr);
    }
}

void MapClassesViaJVMTI() {
    Log("\n[*] Attempting JVMTI enumeration...");
    jvmtiEnv* jvmti = nullptr;
    if (g_jvm->GetEnv((void**)&jvmti, JVMTI_VERSION_1_2) != JNI_OK || jvmti == nullptr) return;
    
    jint classCount = 0;
    jclass* classes = nullptr;
    if (jvmti->GetLoadedClasses(&classCount, &classes) != JVMTI_ERROR_NONE) return;
    
    for (jint i = 0; i < classCount; i++) {
        ProcessClass(g_env, classes[i], GetTypeSignature(g_env, classes[i]));
    }
    jvmti->Deallocate((unsigned char*)classes);
}

std::string GetDllDirectory() {
    wchar_t path[MAX_PATH];
    if (GetModuleFileNameW(g_hModule, path, MAX_PATH) == 0) return "C:\\";
    std::wstring wpath(path);
    std::string fs(wpath.begin(), wpath.end());
    size_t lastSlash = fs.find_last_of("\\/");
    return (lastSlash != std::string::npos) ? fs.substr(0, lastSlash + 1) : "";
}

DWORD WINAPI MapperThread(LPVOID lpParam) {
    AllocConsole();
    FILE* pFile;
    freopen_s(&pFile, "CONOUT$", "w", stdout);
    freopen_s(&pFile, "CONOUT$", "w", stderr);
    SetConsoleTitleW(L"Minecraft Class Mapper");
    
    std::string dllDir = GetDllDirectory();
    g_logFile.open(dllDir + "mapper_log.txt");
    g_mappingFile.open(dllDir + "class_mappings.txt");
    
    Log("========================================");
    Log("  Minecraft Class Mapper v1.1");
    Log("========================================\n");
    
    if (AttachToJVM()) {
        MapClassesViaJVMTI();
        MapClassesViaClassLoaderReflection();
        MapKnownClasses();
        g_jvm->DetachCurrentThread();
    }
    
    Log("\n[+] Mapping complete. Output saved to class_mappings.txt");
    g_logFile.close();
    g_mappingFile.close();
    return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {
        g_hModule = hModule;
        DisableThreadLibraryCalls(hModule);
        CreateThread(nullptr, 0, MapperThread, nullptr, 0, nullptr);
    }
    return TRUE;
}
