#include "errorManager.hpp"

// ═══════════════════════════════════════════════════════
//  ErrorManager — Implémentation
// ═══════════════════════════════════════════════════════

void ErrorManager::logError(ErrorCode code, ErrorSeverity severity, 
                            const String& message, const String& module) {
    // Récupérer le slot actuel dans le buffer circulaire
    ErrorInfo& error = errors[head];
    
    error.code = code;
    error.severity = severity;
    error.timestamp = millis();
    
    // Copie sécurisée des chaînes (taille fixe)
    strncpy(error.message, message.c_str(), sizeof(error.message) - 1);
    error.message[sizeof(error.message) - 1] = '\0';
    
    strncpy(error.module, module.c_str(), sizeof(error.module) - 1);
    error.module[sizeof(error.module) - 1] = '\0';
    
    // Avancer dans le buffer circulaire
    head = (head + 1) % MAX_ERRORS;
    if (errorCount < MAX_ERRORS) {
        errorCount++;
    }
    
    // Appeler le callback si défini
    if (errorCallback) {
        errorCallback(error);
    }
}

void ErrorManager::setErrorCallback(std::function<void(const ErrorInfo&)> callback) {
    errorCallback = callback;
}

std::vector<ErrorInfo> ErrorManager::getRecentErrors(size_t count) const {
    count = min(count, errorCount);
    std::vector<ErrorInfo> result;
    result.reserve(count);
    
    // Récupérer les N derniers éléments du buffer circulaire
    size_t start = (head - count + MAX_ERRORS) % MAX_ERRORS;
    for (size_t i = 0; i < count; i++) {
        result.push_back(errors[(start + i) % MAX_ERRORS]);
    }
    
    return result;
}

std::vector<ErrorInfo> ErrorManager::getErrorsBySeverity(ErrorSeverity severity) const {
    std::vector<ErrorInfo> filtered;
    
    for (size_t i = 0; i < errorCount; i++) {
        if (errors[i].severity == severity) {
            filtered.push_back(errors[i]);
        }
    }
    
    return filtered;
}

std::vector<ErrorInfo> ErrorManager::getErrorsByCode(ErrorCode code) const {
    std::vector<ErrorInfo> filtered;
    
    for (size_t i = 0; i < errorCount; i++) {
        if (errors[i].code == code) {
            filtered.push_back(errors[i]);
        }
    }
    
    return filtered;
}

void ErrorManager::clearErrors() {
    head = 0;
    errorCount = 0;
}

bool ErrorManager::hasCriticalErrors() const {
    for (size_t i = 0; i < errorCount; i++) {
        if (errors[i].severity == ErrorSeverity::CRITICAL) {
            return true;
        }
    }
    return false;
}

size_t ErrorManager::getErrorCountBySeverity(ErrorSeverity severity) const {
    size_t count = 0;
    for (size_t i = 0; i < errorCount; i++) {
        if (errors[i].severity == severity) {
            count++;
        }
    }
    return count;
}

ErrorInfo ErrorManager::getLastError() const {
    if (errorCount == 0) {
        // Retourner une erreur vide
        ErrorInfo empty;
        empty.code = ErrorCode::NONE;
        empty.severity = ErrorSeverity::INFO;
        empty.timestamp = 0;
        strcpy(empty.message, "");
        strcpy(empty.module, "");
        return empty;
    }
    
    // Retourner le dernier élément ajouté
    size_t lastIndex = (head - 1 + MAX_ERRORS) % MAX_ERRORS;
    return errors[lastIndex];
}