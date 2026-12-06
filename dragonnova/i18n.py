"""
DragonNova-LLM Internationalization (i18n) Module

Provides language support for CLI and interface.
Automatically detects system locale and falls back to English.
"""

import json
import os
import locale
from pathlib import Path


class I18n:
    """Internationalization manager for DragonNova-LLM"""
    
    def __init__(self, language=None):
        """
        Initialize i18n with specified or detected language.
        
        Args:
            language: Language code ('en', 'ru', etc.) or None for auto-detect
        """
        self.language = language or self._detect_language()
        self.strings = self._load_strings(self.language)
        
    def _detect_language(self):
        """
        Detect system language from environment.
        
        Returns:
            Language code ('en', 'ru', etc.)
        """
        # Check DRAGONNOVA_LANGUAGE environment variable first
        env_lang = os.environ.get('DRAGONNOVA_LANGUAGE')
        if env_lang and env_lang in self._available_languages():
            return env_lang
        
        # Check LANG environment variable
        lang_env = os.environ.get('LANG', 'en_US')
        lang_code = lang_env.split('_')[0].lower()
        
        # Map common language codes
        language_map = {
            'ru': 'ru',
            'en': 'en',
            'de': 'en',  # Fallback to English if German not available
            'zh': 'en',  # Fallback to English if Mandarin not available
        }
        
        return language_map.get(lang_code, 'en')
    
    def _available_languages(self):
        """Get list of available language files."""
        i18n_dir = Path(__file__).parent / 'i18n'
        if not i18n_dir.exists():
            return ['en']
        
        languages = []
        for f in i18n_dir.glob('*.json'):
            lang_code = f.stem
            if lang_code != '__pycache__':
                languages.append(lang_code)
        
        return languages or ['en']
    
    def _load_strings(self, language):
        """
        Load language strings from JSON file.
        
        Args:
            language: Language code ('en', 'ru', etc.)
            
        Returns:
            Dictionary of translated strings, falls back to English
        """
        i18n_dir = Path(__file__).parent / 'i18n'
        lang_file = i18n_dir / f'{language}.json'
        
        # Try requested language
        if lang_file.exists():
            try:
                with open(lang_file, 'r', encoding='utf-8') as f:
                    return json.load(f)
            except (json.JSONDecodeError, IOError):
                pass
        
        # Fallback to English
        en_file = i18n_dir / 'en.json'
        if en_file.exists():
            try:
                with open(en_file, 'r', encoding='utf-8') as f:
                    return json.load(f)
            except (json.JSONDecodeError, IOError):
                pass
        
        # Return empty dict if no files found
        return {}
    
    def get(self, key, default=None):
        """
        Get translated string by key.
        
        Args:
            key: String key (e.g., 'welcome', 'run_desc')
            default: Default value if key not found
            
        Returns:
            Translated string or default
        """
        if key in self.strings:
            return self.strings[key]
        
        if default is not None:
            return default
        
        # Return key itself as fallback
        return f'[{key}]'
    
    def set_language(self, language):
        """Change language dynamically."""
        if language in self._available_languages():
            self.language = language
            self.strings = self._load_strings(language)
        else:
            # Silently fall back to English
            self.language = 'en'
            self.strings = self._load_strings('en')
    
    def list_available(self):
        """Get list of available languages."""
        return self._available_languages()


# Global instance for easy access
_i18n_instance = None


def init(language=None):
    """Initialize global i18n instance."""
    global _i18n_instance
    _i18n_instance = I18n(language)
    return _i18n_instance


def get(key, default=None):
    """Get translated string using global i18n instance."""
    global _i18n_instance
    if _i18n_instance is None:
        _i18n_instance = I18n()
    return _i18n_instance.get(key, default)


def set_language(language):
    """Set language for global i18n instance."""
    global _i18n_instance
    if _i18n_instance is None:
        _i18n_instance = I18n()
    _i18n_instance.set_language(language)


def list_available():
    """Get list of available languages."""
    if _i18n_instance is None:
        I18n().list_available()
    return _i18n_instance.list_available()
